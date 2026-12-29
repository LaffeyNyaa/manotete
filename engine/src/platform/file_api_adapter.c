#include "manotete/engine/platform/file_api_adapter.h"

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

// Android's ContentResolver only accepts modes without the stdio "b" suffix.
#if defined(SDL_PLATFORM_ANDROID)
#define INPUT_MODE "r"
#define OUTPUT_MODE "w"
#else
#define INPUT_MODE "rb"
#define OUTPUT_MODE "wb"
#endif

// SDL's path API takes NUL-terminated text while every caller passes borrowed
// bytes, so each crossing copies the bytes into one owned buffer.
static char *duplicate_text(const char *text, size_t size) {
    if (text == NULL && size != 0U) {
        return NULL;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size > 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return copy;
}

static SDL_IOStream *open_stream(const char *path, size_t path_size,
                                 const char *mode) {
    if (path == NULL || path_size == 0U ||
        memchr(path, '\0', path_size) != NULL) {
        errno = EINVAL;
        return NULL;
    }

    char *text = duplicate_text(path, path_size);

    if (text == NULL) {
        errno = ENOMEM;
        return NULL;
    }

    SDL_ClearError();
    SDL_IOStream *stream = SDL_IOFromFile(text, mode);
    free(text);

    if (stream == NULL) {
        errno = EIO;
    }

    return stream;
}

SDL_IOStream *mano_file_api_open_input(const char *path, size_t path_size) {
    return open_stream(path, path_size, INPUT_MODE);
}

SDL_IOStream *mano_file_api_open_output(const char *path, size_t path_size) {
    return open_stream(path, path_size, OUTPUT_MODE);
}

bool mano_file_api_close(SDL_IOStream *stream) {
    return stream == NULL || SDL_CloseIO(stream);
}

bool mano_file_api_seek(SDL_IOStream *stream, uint64_t offset) {
    if (stream == NULL || offset > (uint64_t)INT64_MAX) {
        return false;
    }

    const Sint64 target = (Sint64)offset;
    return SDL_SeekIO(stream, target, SDL_IO_SEEK_SET) == target;
}

static mano_file_kind_t kind_of(SDL_PathType type) {
    switch (type) {
    case SDL_PATHTYPE_FILE:
        return MANO_FILE_KIND_FILE;
    case SDL_PATHTYPE_DIRECTORY:
        return MANO_FILE_KIND_DIRECTORY;
    default:
        return MANO_FILE_KIND_OTHER;
    }
}

mano_status_t mano_file_api_info(const char *path, size_t path_size,
                                 mano_file_info_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    out->kind = MANO_FILE_KIND_MISSING;
    out->size = 0U;
    out->modified = 0;

    if (path == NULL || path_size == 0U ||
        memchr(path, '\0', path_size) != NULL) {
        return MANO_OK;
    }

    char *text = duplicate_text(path, path_size);

    if (text == NULL) {
        errno = ENOMEM;
        return MANO_ERR_IO;
    }

    SDL_PathInfo info;
    SDL_ClearError();
    const bool present = SDL_GetPathInfo(text, &info);

    free(text);

    if (!present) {
        return MANO_OK;
    }

    out->kind = kind_of(info.type);

    if (out->kind == MANO_FILE_KIND_FILE) {
        out->size = (uint64_t)info.size;
        // SDL reports the modification time in nanoseconds since the Unix
        // epoch; the rest of the engine compares whole seconds.
        const Sint64 seconds = info.modify_time / 1000000000;
        out->modified = (int64_t)seconds;
    }

    return MANO_OK;
}

bool mano_file_api_is_link(const char *path, size_t path_size) {
#if defined(_WIN32)
    if (path == NULL || path_size == 0U ||
        memchr(path, '\0', path_size) != NULL ||
        path_size > (size_t)INT32_MAX) {
        return false;
    }

    // A junction reports itself as a plain directory, so the reparse attribute
    // is the only way to see it before the write follows it.
    char *text = duplicate_text(path, path_size);

    if (text == NULL) {
        return false;
    }

    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text,
                                           (int)path_size, NULL, 0);

    wchar_t *wide =
        needed > 0 ? malloc(((size_t)needed + 1U) * sizeof(wchar_t)) : NULL;

    bool linked = false;

    if (wide != NULL &&
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, (int)path_size,
                            wide, needed) == needed) {
        wide[needed] = L'\0';
        const DWORD attributes = GetFileAttributesW(wide);

        linked = attributes != INVALID_FILE_ATTRIBUTES &&
                 (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0U;
    }

    free(wide);
    free(text);
    return linked;
#else
    (void)path;
    (void)path_size;
    return false;
#endif
}

mano_status_t mano_file_api_write(const char *path, size_t path_size,
                                  const uint8_t *data, size_t data_size) {
    if (data == NULL && data_size != 0U) {
        return MANO_ERR_INVALID;
    }

    // A link at the target would let the write follow it to a file the game
    // never chose; every caller stages a fresh path, so a link is never wanted.
    if (mano_file_api_is_link(path, path_size)) {
        errno = EINVAL;
        return MANO_ERR_INVALID;
    }

    SDL_IOStream *stream = mano_file_api_open_output(path, path_size);

    if (stream == NULL) {
        return errno == ENOENT || errno == ENOTDIR ? MANO_ERR_NOT_FOUND
                                                   : MANO_ERR_IO;
    }

    SDL_ClearError();

    bool ok =
        data_size == 0U || SDL_WriteIO(stream, data, data_size) == data_size;

    if (SDL_GetIOStatus(stream) == SDL_IO_STATUS_ERROR) {
        ok = false;
    }

    if (!SDL_CloseIO(stream)) {
        ok = false;
    }

    if (ok) {
        return MANO_OK;
    }

    errno = EIO;
    return MANO_ERR_IO;
}

mano_status_t mano_file_api_remove(const char *path, size_t path_size) {
    char *text = duplicate_text(path, path_size);

    if (text == NULL) {
        errno = path == NULL && path_size != 0U ? EINVAL : ENOMEM;
        return MANO_ERR_IO;
    }

    SDL_ClearError();
    const bool removed = SDL_RemovePath(text);

    if (removed) {
        free(text);
        return MANO_OK;
    }

    // A path already gone when the removal ran counts as nothing being there.
    SDL_PathInfo info;
    const bool still_there = SDL_GetPathInfo(text, &info);

    free(text);

    if (!still_there) {
        return MANO_ERR_NOT_FOUND;
    }

    errno = EIO;
    return MANO_ERR_IO;
}

mano_status_t mano_file_api_make_directory(const char *path, size_t path_size) {
    char *text = duplicate_text(path, path_size);

    if (text == NULL || text[0] == '\0') {
        free(text);
        errno = EINVAL;
        return MANO_ERR_IO;
    }

    // SDL_CreateDirectory builds missing parents and treats an existing
    // directory as success, so the exclusive case is probed first.
    SDL_PathInfo info;
    SDL_ClearError();

    if (SDL_GetPathInfo(text, &info)) {
        const bool already = info.type == SDL_PATHTYPE_DIRECTORY;
        free(text);

        if (already) {
            return MANO_ERR_STATE;
        }

        errno = EEXIST;
        return MANO_ERR_IO;
    }

    SDL_ClearError();
    const bool created = SDL_CreateDirectory(text);

    free(text);

    if (created) {
        return MANO_OK;
    }

    errno = EIO;
    return MANO_ERR_IO;
}

mano_status_t mano_file_api_rename(const char *source, size_t source_size,
                                   const char *destination,
                                   size_t destination_size) {
    char *source_text = duplicate_text(source, source_size);
    char *destination_text = duplicate_text(destination, destination_size);

    if (source_text == NULL || destination_text == NULL) {
        free(source_text);
        free(destination_text);
        errno = ENOMEM;
        return MANO_ERR_IO;
    }

    SDL_ClearError();
    const bool renamed = SDL_RenamePath(source_text, destination_text);

    free(source_text);
    free(destination_text);

    if (!renamed) {
        errno = EIO;
        return MANO_ERR_IO;
    }

    return MANO_OK;
}

typedef struct enumerate_state {
    mano_file_api_entry_visitor_t visitor;
    void *user;
    bool stopped;
    bool failed;
} enumerate_state;

static SDL_EnumerationResult visit_entry(void *userdata, const char *dirname,
                                         const char *fname) {
    enumerate_state *state = userdata;

    if (fname == NULL || strcmp(fname, ".") == 0 || strcmp(fname, "..") == 0) {
        return SDL_ENUM_CONTINUE;
    }

    // SDL hands over a directory name already ending in a separator, so the
    // entry path is one concatenation; the info probe follows symlinks.
    const size_t directory_size = strlen(dirname);
    const size_t name_size = strlen(fname);
    char *joined = malloc(directory_size + name_size + 1U);

    if (joined == NULL) {
        state->failed = true;
        return SDL_ENUM_FAILURE;
    }

    memcpy(joined, dirname, directory_size);
    memcpy(joined + directory_size, fname, name_size + 1U);

    mano_file_info_t info = {0};

    (void)mano_file_api_info(joined, directory_size + name_size, &info);

    free(joined);

    bool keep_going = true;

    if (info.kind == MANO_FILE_KIND_FILE ||
        info.kind == MANO_FILE_KIND_DIRECTORY) {
        keep_going =
            state->visitor(fname, name_size,
                           info.kind == MANO_FILE_KIND_DIRECTORY, state->user);
    }

    if (keep_going) {
        return SDL_ENUM_CONTINUE;
    }

    state->stopped = true;
    return SDL_ENUM_SUCCESS;
}

mano_status_t mano_file_api_enumerate(const char *directory,
                                      size_t directory_size,
                                      mano_file_api_entry_visitor_t visitor,
                                      void *user) {
    if (visitor == NULL) {
        return MANO_ERR_INVALID;
    }

    char *text = duplicate_text(directory, directory_size);

    if (text == NULL) {
        errno = ENOMEM;
        return MANO_ERR_IO;
    }

    SDL_PathInfo info;
    SDL_ClearError();

    if (!SDL_GetPathInfo(text, &info) || info.type != SDL_PATHTYPE_DIRECTORY) {
        free(text);
        return MANO_ERR_NOT_FOUND;
    }

    enumerate_state state = {visitor, user, false, false};
    SDL_ClearError();
    const bool ok = SDL_EnumerateDirectory(text, visit_entry, &state);

    free(text);

    if (state.failed || (!ok && !state.stopped)) {
        errno = EIO;
        return MANO_ERR_IO;
    }

    return MANO_OK;
}

static char lower_ascii(char character) {
    return character >= 'A' && character <= 'Z' ? (char)(character - 'A' + 'a')
                                                : character;
}

bool mano_file_api_equals_ignore_case(const char *left, size_t left_size,
                                      const char *right, size_t right_size) {
    if (left_size != right_size) {
        return false;
    }

    for (size_t index = 0U; index < left_size; ++index) {
        if (lower_ascii(left[index]) != lower_ascii(right[index])) {
            return false;
        }
    }

    return true;
}
