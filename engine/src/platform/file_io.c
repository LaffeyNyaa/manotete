#include "manotete/engine/platform/file_io.h"

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/platform/failure_queue.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_api_adapter.h"

static const char CONTENT_URI_PREFIX[] = "content://";

static const size_t CONTENT_URI_PREFIX_SIZE = sizeof(CONTENT_URI_PREFIX) - 1U;

// The chunk one streaming pass reads or writes at a time.
#define FILE_IO_CHUNK_BYTES (64U * 1024U)

void mano_file_io_set_failure_handler(mano_file_failure_handler_t handler,
                                      void *user) {
    (void)mano_file_failure_queue_set_handler(
        mano_file_failure_queue_instance(), handler, user);
}

// A bare code stands in when the backend recorded no message, so a report
// always carries a reason.
static void report_failure(mano_file_operation_t operation, const char *path,
                           size_t path_size, int code) {
    char hint[24] = {0};
    const int written = snprintf(hint, sizeof(hint), "errno %d", code);

    const size_t hint_size = written < 0 ? 0U
                             : (size_t)written < sizeof(hint)
                                 ? (size_t)written
                                 : sizeof(hint) - 1U;

    const mano_file_failure_t failure = {operation, path, path_size, hint,
                                         hint_size};

    (void)mano_file_failure_queue_handle(mano_file_failure_queue_instance(),
                                         &failure);
}

static mano_status_t classify_open_error(void) {
    return errno == ENOENT || errno == ENOTDIR ? MANO_ERR_NOT_FOUND
                                               : MANO_ERR_IO;
}

static mano_bytes_result_t make_bytes(mano_status_t status, unsigned char *data,
                                      size_t size) {
    mano_bytes_result_t result = {status, data, size};
    return result;
}

static mano_text_result_t make_text(mano_status_t status, char *text) {
    mano_text_result_t result = {status, text};
    return result;
}

bool mano_file_io_is_content_uri(const char *path, size_t path_size) {
    return path != NULL && path_size >= CONTENT_URI_PREFIX_SIZE &&
           memcmp(path, CONTENT_URI_PREFIX, CONTENT_URI_PREFIX_SIZE) == 0;
}

mano_status_t mano_file_io_info(const char *path, size_t path_size,
                                mano_file_info_t *out) {
    return mano_file_api_info(path, path_size, out);
}

mano_status_t mano_file_io_exists(const char *path, size_t path_size,
                                  bool *exists) {
    if (exists == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_file_info_t info = {0};

    const mano_status_t status = mano_file_api_info(path, path_size, &info);

    *exists = info.kind == MANO_FILE_KIND_FILE;
    return status;
}

mano_status_t mano_file_io_is_directory(const char *path, size_t path_size,
                                        bool *is_directory) {
    if (is_directory == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_file_info_t info = {0};

    const mano_status_t status = mano_file_api_info(path, path_size, &info);

    *is_directory = info.kind == MANO_FILE_KIND_DIRECTORY;
    return status;
}

mano_status_t mano_file_io_size(const char *path, size_t path_size,
                                uint64_t *size) {
    if (size == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_file_info_t info = {0};

    if (mano_file_api_info(path, path_size, &info) != MANO_OK ||
        info.kind != MANO_FILE_KIND_FILE) {
        return MANO_ERR_NOT_FOUND;
    }

    *size = info.size;
    return MANO_OK;
}

mano_status_t mano_file_io_modified(const char *path, size_t path_size,
                                    int64_t *modified) {
    if (modified == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_file_info_t info = {0};

    if (mano_file_api_info(path, path_size, &info) != MANO_OK ||
        info.kind != MANO_FILE_KIND_FILE) {
        return MANO_ERR_NOT_FOUND;
    }

    *modified = info.modified;
    return MANO_OK;
}

// One growing byte block filled a chunk at a time from an open stream.
typedef struct {
    unsigned char *data;
    size_t size;
    size_t capacity;
} read_buffer;

static mano_status_t read_buffer_append(read_buffer *buffer,
                                        const uint8_t *chunk, size_t count) {
    if (buffer->capacity - buffer->size < count) {
        size_t capacity =
            buffer->capacity == 0U ? FILE_IO_CHUNK_BYTES : buffer->capacity;

        while (capacity - buffer->size < count) {
            if (capacity > SIZE_MAX / 2U) {
                return MANO_ERR_RANGE;
            }

            capacity *= 2U;
        }

        unsigned char *grown = realloc(buffer->data, capacity);

        if (grown == NULL) {
            return MANO_ERR_ALLOC;
        }

        buffer->data = grown;
        buffer->capacity = capacity;
    }

    memcpy(buffer->data + buffer->size, chunk, count);
    buffer->size += count;
    return MANO_OK;
}

// @return The block read, never NULL on success (an empty file yields one
// byte), or NULL with `*status` set.
static unsigned char *read_all(const char *path, size_t path_size, size_t limit,
                               mano_status_t *status, size_t *out_size) {
    *status = MANO_OK;

    if (limit == 0U) {
        unsigned char *empty = malloc(1U);

        if (empty == NULL) {
            *status = MANO_ERR_ALLOC;
            return NULL;
        }

        *out_size = 0U;
        return empty;
    }

    SDL_IOStream *stream = mano_file_api_open_input(path, path_size);

    if (stream == NULL) {
        *status = classify_open_error();
        return NULL;
    }

    read_buffer buffer = {NULL, 0U, 0U};
    uint8_t chunk[FILE_IO_CHUNK_BYTES];
    size_t remaining = limit;

    while (remaining > 0U) {
        const size_t want =
            remaining < sizeof(chunk) ? remaining : sizeof(chunk);

        SDL_ClearError();
        const size_t count = SDL_ReadIO(stream, chunk, want);

        const mano_status_t appended =
            count > 0U ? read_buffer_append(&buffer, chunk, count) : MANO_OK;

        if (appended != MANO_OK) {
            *status = appended;
            break;
        }

        if (count < want) {
            if (SDL_GetIOStatus(stream) == SDL_IO_STATUS_ERROR) {
                *status = MANO_ERR_IO;
            }

            break;
        }

        remaining -= count;
    }

    if (mano_file_api_close(stream) != MANO_OK && *status == MANO_OK) {
        *status = MANO_ERR_IO;
    }

    if (*status != MANO_OK) {
        free(buffer.data);
        return NULL;
    }

    if (buffer.data == NULL) {
        buffer.data = malloc(1U);

        if (buffer.data == NULL) {
            *status = MANO_ERR_ALLOC;
            return NULL;
        }
    }

    *out_size = buffer.size;
    return buffer.data;
}

mano_bytes_result_t mano_file_io_read_prefix(const char *path, size_t path_size,
                                             size_t max_bytes) {
    if (path == NULL && path_size != 0U) {
        return make_bytes(MANO_ERR_INVALID, NULL, 0U);
    }

    mano_status_t status = MANO_OK;
    size_t size = 0U;

    unsigned char *data = read_all(path, path_size, max_bytes, &status, &size);

    return status == MANO_OK ? make_bytes(MANO_OK, data, size)
                             : make_bytes(status, NULL, 0U);
}

mano_bytes_result_t mano_file_io_read(const char *path, size_t path_size) {
    if (path == NULL && path_size != 0U) {
        return make_bytes(MANO_ERR_INVALID, NULL, 0U);
    }

    mano_status_t status = MANO_OK;
    size_t size = 0U;
    unsigned char *data = read_all(path, path_size, SIZE_MAX, &status, &size);

    return status == MANO_OK ? make_bytes(MANO_OK, data, size)
                             : make_bytes(status, NULL, 0U);
}

mano_status_t mano_file_io_read_range(const char *path, size_t path_size,
                                      uint64_t offset, uint8_t *out,
                                      size_t out_size) {
    if (out == NULL || out_size == 0U) {
        return MANO_ERR_INVALID;
    }

    if (offset > (uint64_t)INT64_MAX) {
        return MANO_ERR_RANGE;
    }

    SDL_IOStream *stream = mano_file_api_open_input(path, path_size);

    if (stream == NULL) {
        return classify_open_error();
    }

    mano_status_t status = MANO_OK;

    if (mano_file_api_seek(stream, offset) != MANO_OK) {
        status = MANO_ERR_IO;
    } else {
        SDL_ClearError();
        const size_t count = SDL_ReadIO(stream, out, out_size);

        if (count != out_size) {
            status = SDL_GetIOStatus(stream) == SDL_IO_STATUS_ERROR
                         ? MANO_ERR_IO
                         : MANO_ERR_RANGE;
        }
    }

    if (mano_file_api_close(stream) != MANO_OK && status == MANO_OK) {
        status = MANO_ERR_IO;
    }

    return status;
}

mano_text_result_t mano_file_io_read_text(const char *path, size_t path_size) {
    mano_status_t status = MANO_OK;
    size_t size = 0U;
    unsigned char *data = read_all(path, path_size, SIZE_MAX, &status, &size);

    if (status != MANO_OK) {
        return make_text(status, NULL);
    }

    // One extra byte turns the block into NUL-terminated text the caller frees.
    char *text = malloc(size + 1U);

    if (text == NULL) {
        free(data);
        return make_text(MANO_ERR_ALLOC, NULL);
    }

    if (size > 0U) {
        memcpy(text, data, size);
    }

    text[size] = '\0';
    free(data);
    return make_text(MANO_OK, text);
}

mano_status_t mano_file_io_write(const char *path, size_t path_size,
                                 const uint8_t *data, size_t data_size) {
    const mano_status_t status =
        mano_file_api_write(path, path_size, data, data_size);

    if (status != MANO_OK) {
        report_failure(MANO_FILE_OPERATION_WRITE, path, path_size, errno);
    }

    return status;
}

mano_status_t mano_file_io_write_text(const char *path, size_t path_size,
                                      const char *text, size_t text_size) {
    return mano_file_io_write(path, path_size, (const uint8_t *)text,
                              text_size);
}

mano_status_t mano_file_io_write_text_quiet(const char *path, size_t path_size,
                                            const char *text,
                                            size_t text_size) {
    return mano_file_api_write(path, path_size, (const uint8_t *)text,
                               text_size);
}

mano_status_t mano_file_io_write_atomic(const char *path, size_t path_size,
                                        const uint8_t *data, size_t data_size) {
    const mano_text_result_t staged = mano_file_temp_path(path, path_size);

    if (staged.status != MANO_OK) {
        return staged.status;
    }

    const mano_file_path_pair_t swap = {staged.text, strlen(staged.text), path,
                                        path_size};

    mano_status_t status =
        mano_file_api_write(staged.text, swap.source_size, data, data_size);

    if (status == MANO_OK) {
        status = mano_file_api_rename(staged.text, swap.source_size, path,
                                      path_size);
    }

    if (status != MANO_OK) {
        const int code = errno;
        (void)mano_file_api_remove(staged.text, swap.source_size);
        report_failure(MANO_FILE_OPERATION_WRITE, path, path_size, code);
    }

    free(staged.text);
    return status;
}

mano_status_t mano_file_io_write_atomic_text(const char *path, size_t path_size,
                                             const char *text,
                                             size_t text_size) {
    return mano_file_io_write_atomic(path, path_size, (const uint8_t *)text,
                                     text_size);
}

mano_status_t mano_file_io_copy(const mano_file_path_pair_t *paths) {
    if (paths == NULL) {
        return MANO_ERR_INVALID;
    }

    SDL_IOStream *input =
        mano_file_api_open_input(paths->source, paths->source_size);

    if (input == NULL) {
        const mano_status_t status = classify_open_error();

        report_failure(MANO_FILE_OPERATION_COPY, paths->source,
                       paths->source_size, errno);

        return status;
    }

    SDL_IOStream *output =
        mano_file_api_open_output(paths->destination, paths->destination_size);

    if (output == NULL) {
        const mano_status_t status = classify_open_error();
        const int code = errno;

        (void)mano_file_api_close(input);

        report_failure(MANO_FILE_OPERATION_COPY, paths->destination,
                       paths->destination_size, code);

        return status;
    }

    uint8_t chunk[FILE_IO_CHUNK_BYTES];
    mano_status_t status = MANO_OK;
    const char *failed_path = paths->destination;
    size_t failed_size = paths->destination_size;

    for (;;) {
        SDL_ClearError();
        const size_t count = SDL_ReadIO(input, chunk, sizeof(chunk));

        if (count == 0U) {
            if (SDL_GetIOStatus(input) == SDL_IO_STATUS_ERROR) {
                status = MANO_ERR_IO;
                failed_path = paths->source;
                failed_size = paths->source_size;
            }

            break;
        }

        SDL_ClearError();

        if (SDL_WriteIO(output, chunk, count) != count) {
            status = MANO_ERR_IO;
            break;
        }
    }

    SDL_ClearError();

    if (mano_file_api_close(output) != MANO_OK && status == MANO_OK) {
        status = MANO_ERR_IO;
    }

    (void)mano_file_api_close(input);

    if (status != MANO_OK) {
        report_failure(MANO_FILE_OPERATION_COPY, failed_path, failed_size,
                       errno);
    }

    return status;
}

mano_status_t mano_file_io_copy_stream(const mano_file_path_pair_t *paths) {
    return mano_file_io_copy(paths);
}

mano_status_t mano_file_io_remove(const char *path, size_t path_size) {
    const mano_status_t status = mano_file_api_remove(path, path_size);

    if (status != MANO_OK && status != MANO_ERR_NOT_FOUND) {
        report_failure(MANO_FILE_OPERATION_REMOVE, path, path_size, errno);
    }

    return status == MANO_ERR_NOT_FOUND ? MANO_OK : status;
}

mano_status_t mano_file_io_remove_quiet(const char *path, size_t path_size) {
    const mano_status_t status = mano_file_api_remove(path, path_size);
    return status == MANO_ERR_NOT_FOUND ? MANO_OK : status;
}

mano_status_t mano_file_io_rename(const mano_file_path_pair_t *paths) {
    if (paths == NULL || paths->source == NULL || paths->destination == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_file_api_rename(paths->source, paths->source_size,
                                paths->destination, paths->destination_size);
}

// One entry of a tree being removed: its path is joined onto the base
// directory, then the child is removed or walked before the base goes away.
typedef struct {
    const char *base;
    size_t base_size;
    bool quiet;
    bool failed;
} tree_remove_state;

static mano_status_t remove_tree_path(const char *path, size_t path_size,
                                      bool quiet);

static bool remove_tree_entry(const char *name, size_t name_size,
                              bool is_directory, void *user) {
    tree_remove_state *state = user;

    const mano_text_result_t child =
        mano_file_join(state->base, state->base_size, name, name_size);

    if (child.status != MANO_OK) {
        state->failed = true;
        return false;
    }

    const size_t child_size = strlen(child.text);

    const mano_status_t status =
        is_directory
            ? remove_tree_path(child.text, child_size, state->quiet)
            : (state->quiet ? mano_file_io_remove_quiet(child.text, child_size)
                            : mano_file_io_remove(child.text, child_size));

    free(child.text);

    if (status != MANO_OK) {
        state->failed = true;
        return false;
    }

    return true;
}

// The callback keeps bool because it is a control-flow hook for the tree
// walk, but its failure reason is recorded in `state->failed`.

static mano_status_t remove_tree_path(const char *path, size_t path_size,
                                      bool quiet) {
    if (path == NULL || path_size == 0U) {
        return MANO_OK;
    }

    mano_file_info_t info = {0};

    (void)mano_file_api_info(path, path_size, &info);

    if (info.kind != MANO_FILE_KIND_DIRECTORY) {
        return quiet ? mano_file_io_remove_quiet(path, path_size)
                     : mano_file_io_remove(path, path_size);
    }

    tree_remove_state state = {path, path_size, quiet, false};

    const mano_status_t status = mano_file_io_entries(
        path, path_size, "*", 1U, MANO_FILE_ENTRY_FILTER_ALL, remove_tree_entry,
        &state);

    if (status != MANO_OK) {
        return status;
    }

    if (state.failed) {
        return MANO_ERR_IO;
    }

    return quiet ? mano_file_io_remove_quiet(path, path_size)
                 : mano_file_io_remove(path, path_size);
}

mano_status_t mano_file_io_remove_tree(const char *path, size_t path_size) {
    return remove_tree_path(path, path_size, false);
}

mano_status_t mano_file_io_remove_tree_quiet(const char *path,
                                             size_t path_size) {
    return remove_tree_path(path, path_size, true);
}

mano_status_t mano_file_io_make_dir(const char *path, size_t path_size) {
    if (path == NULL || path_size == 0U) {
        return MANO_ERR_INVALID;
    }

    // SDL_CreateDirectory builds every missing parent itself and treats an
    // existing directory as success, so one call covers the whole path. It
    // needs NUL-terminated text, so the borrowed bytes are copied.
    char *text = malloc(path_size + 1U);

    if (text == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(text, path, path_size);
    text[path_size] = '\0';

    SDL_ClearError();
    const bool created = SDL_CreateDirectory(text);

    free(text);

    if (created) {
        return MANO_OK;
    }

    errno = EIO;
    report_failure(MANO_FILE_OPERATION_MAKE_DIR, path, path_size, errno);

    return MANO_ERR_IO;
}

mano_status_t mano_file_io_make_dir_exclusive(const char *path,
                                              size_t path_size, bool *created) {
    if (path == NULL || path_size == 0U || created == NULL) {
        return MANO_ERR_INVALID;
    }

    *created = false;

    char *text = malloc(path_size + 1U);

    if (text == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(text, path, path_size);
    text[path_size] = '\0';

    // SDL_CreateDirectory reports success for an existing directory, so the
    // name is probed first: only a path that was absent can be claimed.
    SDL_PathInfo info;
    SDL_ClearError();

    if (SDL_GetPathInfo(text, &info)) {
        free(text);
        return MANO_OK;
    }

    SDL_ClearError();

    if (!SDL_CreateDirectory(text)) {
        free(text);
        errno = EIO;
        return MANO_ERR_IO;
    }

    free(text);
    *created = true;
    return MANO_OK;
}
