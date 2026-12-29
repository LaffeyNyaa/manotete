#include "manotete/game/recording/recording_io.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/recording_text.h"

bool mano_recording_io_fail(char **error, const char *key, size_t key_size) {
    return mano_recording_text_fail(error, key, key_size);
}

bool mano_recording_io_read_lines(const char *path, size_t path_size,
                                  mano_recording_text_list_t *out) {
    if (out == NULL) {
        return false;
    }

    mano_recording_text_list_t lines = {0};
    mano_text_result_t text = mano_file_io_read_text(path, path_size);

    if (text.status != MANO_OK) {
        return false;
    }

    size_t start = 0U;
    size_t size = strlen(text.text);

    for (size_t index = 0; index <= size; ++index) {
        if (index != size && text.text[index] != '\n') {
            continue;
        }

        size_t end = index;

        if (end > start && text.text[end - 1U] == '\r') {
            --end;
        }

        if (mano_recording_text_list_push(&lines, text.text + start,
                                          end - start) != MANO_OK) {
            mano_recording_text_list_destroy(&lines);
            free(text.text);
            return false;
        }

        start = index + 1U;
    }

    free(text.text);
    mano_recording_text_list_destroy(out);
    *out = lines;
    return true;
}

size_t
mano_recording_io_last_content_line(const mano_recording_text_list_t *lines) {
    if (lines == NULL) {
        return 0U;
    }

    for (size_t index = lines->count; index > 0U; --index) {
        if (lines->items[index - 1U][0] != '\0') {
            return index - 1U;
        }
    }

    return lines->count;
}

bool mano_recording_io_append_lines(const char *path, size_t path_size,
                                    const mano_recording_text_list_t *lines) {
    if (path == NULL || lines == NULL) {
        return false;
    }

    size_t existing_size = 0U;
    uint8_t *existing = NULL;
    mano_bytes_result_t current = mano_file_io_read(path, path_size);

    if (current.status == MANO_OK) {
        existing = current.data;
        existing_size = current.size;
    } else if (current.status != MANO_ERR_NOT_FOUND) {
        return false;
    }

    size_t add_size = 0U;

    for (size_t index = 0; index < lines->count; ++index) {
        add_size += strlen(lines->items[index]);
    }

    size_t total = existing_size + add_size;

    if (total < existing_size) {
        free(existing);
        return false;
    }

    uint8_t *combined = malloc(total == 0U ? 1U : total);

    if (combined == NULL) {
        free(existing);
        return false;
    }

    if (existing_size != 0U) {
        memcpy(combined, existing, existing_size);
    }

    size_t offset = existing_size;

    for (size_t index = 0; index < lines->count; ++index) {
        size_t length = strlen(lines->items[index]);

        if (length != 0U) {
            memcpy(combined + offset, lines->items[index], length);
            offset += length;
        }
    }

    free(existing);

    bool ok =
        mano_file_io_write_atomic(path, path_size, combined, offset) == MANO_OK;

    free(combined);
    return ok;
}

bool mano_recording_io_append_line(const char *path, size_t path_size,
                                   const char *line, size_t line_size) {
    mano_recording_text_list_t lines = {0};
    bool ok = mano_recording_text_list_push(&lines, line, line_size) == MANO_OK;

    if (ok) {
        ok = mano_recording_io_append_lines(path, path_size, &lines);
    }

    mano_recording_text_list_destroy(&lines);
    return ok;
}
