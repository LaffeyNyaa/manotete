#include "manotete/engine/platform/file.h"

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/platform/file_api_adapter.h"

struct mano_file_stream {
    SDL_IOStream *stream;
};

static mano_text_result_t make_result(mano_status_t status, char *text) {
    mano_text_result_t result = {status, text};
    return result;
}

// @return An owned NUL-terminated copy of the first `size` bytes at `data`, or
// NULL when allocation fails.
static char *copy_text(const char *data, size_t size) {
    char *text = malloc(size + 1U);

    if (text == NULL) {
        return NULL;
    }

    if (size > 0U) {
        memcpy(text, data, size);
    }

    text[size] = '\0';
    return text;
}

static bool range_valid(const char *text, size_t size) {
    return text != NULL || size == 0U;
}

mano_status_t mano_file_stream_open(const char *path, size_t path_size,
                                    mano_file_stream_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    SDL_IOStream *stream = mano_file_api_open_input(path, path_size);

    if (stream == NULL) {
        return errno == ENOENT || errno == ENOTDIR ? MANO_ERR_NOT_FOUND
                                                   : MANO_ERR_IO;
    }

    mano_file_stream_t *handle = malloc(sizeof(mano_file_stream_t));

    if (handle == NULL) {
        (void)mano_file_api_close(stream);
        return MANO_ERR_ALLOC;
    }

    handle->stream = stream;
    *out = handle;
    return MANO_OK;
}

void mano_file_stream_destroy(mano_file_stream_t *stream) {
    if (stream == NULL) {
        return;
    }

    (void)mano_file_api_close(stream->stream);
    free(stream);
}

mano_status_t mano_file_stream_read_at(mano_file_stream_t *stream,
                                       uint64_t offset, uint8_t *out,
                                       size_t out_size) {
    if (stream == NULL || out == NULL || out_size == 0U) {
        return MANO_ERR_INVALID;
    }

    if (offset > (uint64_t)INT64_MAX) {
        return MANO_ERR_RANGE;
    }

    if (!mano_file_api_seek(stream->stream, offset)) {
        return MANO_ERR_IO;
    }

    SDL_ClearError();
    const size_t count = SDL_ReadIO(stream->stream, out, out_size);

    if (count == out_size) {
        return MANO_OK;
    }

    return SDL_GetIOStatus(stream->stream) == SDL_IO_STATUS_ERROR
               ? MANO_ERR_IO
               : MANO_ERR_RANGE;
}

bool mano_file_has_extension(const char *path, size_t path_size,
                             const char *extension, size_t extension_size) {
    if (extension == NULL || extension_size == 0U || path == NULL) {
        return false;
    }

    if (extension[0] == '.') {
        if (path_size < extension_size) {
            return false;
        }

        return mano_file_api_equals_ignore_case(
            path + path_size - extension_size, extension_size, extension,
            extension_size);
    }

    if (path_size <= extension_size) {
        return false;
    }

    const size_t start = path_size - extension_size;

    if (path[start - 1U] != '.') {
        return false;
    }

    return mano_file_api_equals_ignore_case(path + start, extension_size,
                                            extension, extension_size);
}

mano_text_result_t mano_file_stem(const char *path, size_t path_size) {
    if (!range_valid(path, path_size)) {
        return make_result(MANO_ERR_INVALID, NULL);
    }

    size_t start = 0U;

    for (size_t index = path_size; index > 0U; --index) {
        const char character = path[index - 1U];

        if (character == '/' || character == '\\') {
            start = index;
            break;
        }
    }

    size_t cut = path_size;
    bool has_dot = false;

    for (size_t index = path_size; index > start; --index) {
        if (path[index - 1U] == '.') {
            cut = index - 1U;
            has_dot = true;
            break;
        }
    }

    char *text = copy_text(path == NULL ? "" : path + start,
                           (has_dot ? cut : path_size) - start);

    return text == NULL ? make_result(MANO_ERR_ALLOC, NULL)
                        : make_result(MANO_OK, text);
}

mano_text_result_t mano_file_join(const char *directory, size_t directory_size,
                                  const char *name, size_t name_size) {
    if (!range_valid(directory, directory_size) ||
        !range_valid(name, name_size)) {
        return make_result(MANO_ERR_INVALID, NULL);
    }

    const bool needs_separator = directory_size > 0U &&
                                 directory[directory_size - 1U] != '/' &&
                                 directory[directory_size - 1U] != '\\';

    const size_t total =
        directory_size + (needs_separator ? 1U : 0U) + name_size;

    char *text = malloc(total + 1U);

    if (text == NULL) {
        return make_result(MANO_ERR_ALLOC, NULL);
    }

    size_t at = 0U;

    if (directory_size > 0U) {
        memcpy(text, directory, directory_size);
        at = directory_size;
    }

    if (needs_separator) {
        text[at++] = '/';
    }

    if (name_size > 0U) {
        memcpy(text + at, name, name_size);
        at += name_size;
    }

    text[at] = '\0';
    return make_result(MANO_OK, text);
}

mano_text_result_t mano_file_parent_path(const char *path, size_t path_size) {
    if (!range_valid(path, path_size)) {
        return make_result(MANO_ERR_INVALID, NULL);
    }

    size_t cut = path_size;
    bool has_separator = false;

    for (size_t index = path_size; index > 0U; --index) {
        const char character = path[index - 1U];

        if (character == '/' || character == '\\') {
            cut = index - 1U;
            has_separator = true;
            break;
        }
    }

    if (!has_separator) {
        char *empty = copy_text("", 0U);

        return empty == NULL ? make_result(MANO_ERR_ALLOC, NULL)
                             : make_result(MANO_OK, empty);
    }

    // A root separator keeps itself as its own parent and a drive path keeps
    // its `C:/` root.
    if (cut == 0U) {
        const bool root = path[0] == '/' || path[0] == '\\';
        char *text = copy_text(root ? path : "", root ? 1U : 0U);

        return text == NULL ? make_result(MANO_ERR_ALLOC, NULL)
                            : make_result(MANO_OK, text);
    }

    const bool is_drive_root =
        cut == 2U && path[1] == ':' && (path[2] == '/' || path[2] == '\\');

    const size_t size = is_drive_root ? 3U : cut;
    char *text = copy_text(path, size);

    return text == NULL ? make_result(MANO_ERR_ALLOC, NULL)
                        : make_result(MANO_OK, text);
}

mano_text_result_t mano_file_generic_path(const char *path, size_t path_size) {
    if (!range_valid(path, path_size)) {
        return make_result(MANO_ERR_INVALID, NULL);
    }

    char *text = malloc(path_size + 1U);

    if (text == NULL) {
        return make_result(MANO_ERR_ALLOC, NULL);
    }

    for (size_t index = 0U; index < path_size; ++index) {
        text[index] = path[index] == '\\' ? '/' : path[index];
    }

    text[path_size] = '\0';
    return make_result(MANO_OK, text);
}

// @return A fresh generator seed. The token only keeps two concurrent writers
// apart, never resists guessing, so a seed per call taken from SDL's
// thread-safe random bits and the performance counter is enough and keeps no
// process-wide generator in a static.
static Uint64 seed_state(void) {
    Uint64 state = 0U;
    (void)SDL_rand_bits_r(&state);
    return state ^ (Uint64)SDL_GetPerformanceCounter();
}

// Writes `length` lowercase hexadecimal characters plus a terminator.
static void fill_token(char *out, size_t length, Uint64 *state) {
    static const char DIGITS[] = "0123456789abcdef";

    for (size_t index = 0U; index < length; ++index) {
        out[index] = DIGITS[SDL_rand_bits_r(state) & 0x0FU];
    }

    out[length] = '\0';
}

mano_text_result_t mano_file_random_token(size_t length) {
    if (length == SIZE_MAX) {
        return make_result(MANO_ERR_ALLOC, NULL);
    }

    char *text = malloc(length + 1U);

    if (text == NULL) {
        return make_result(MANO_ERR_ALLOC, NULL);
    }

    Uint64 state = seed_state();
    fill_token(text, length, &state);
    return make_result(MANO_OK, text);
}

mano_text_result_t mano_file_temp_path(const char *path, size_t path_size) {
    if (!range_valid(path, path_size)) {
        return make_result(MANO_ERR_INVALID, NULL);
    }

    size_t cut = path_size;
    bool has_separator = false;

    for (size_t index = path_size; index > 0U; --index) {
        const char character = path[index - 1U];

        if (character == '/' || character == '\\') {
            cut = index - 1U;
            has_separator = true;
            break;
        }
    }

    const size_t directory_size = has_separator ? cut + 1U : 0U;
    const size_t name_size = path_size - directory_size;

    // `<directory>.<name>.tmp_` plus the sixteen-character token.
    const size_t total = directory_size + 1U + name_size + 5U + 16U;
    char *text = malloc(total + 1U);

    if (text == NULL) {
        return make_result(MANO_ERR_ALLOC, NULL);
    }

    size_t at = 0U;

    if (directory_size > 0U) {
        memcpy(text, path, directory_size);
        at += directory_size;
    }

    text[at++] = '.';

    if (name_size > 0U) {
        memcpy(text + at, path + directory_size, name_size);
        at += name_size;
    }

    memcpy(text + at, ".tmp_", 5U);
    at += 5U;

    Uint64 state = seed_state();
    fill_token(text + at, 16U, &state);
    return make_result(MANO_OK, text);
}
