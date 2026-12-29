#include "manotete/engine/ui/font_blob_reader.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/platform/file_io.h"

void mano_font_blob_release(mano_font_blob_t *blob) {
    if (blob == NULL) {
        return;
    }

    free(blob->bytes);
    free(blob);
}

mano_status_t mano_font_blob_read(const char *path, size_t path_size,
                                  bool required, mano_font_blob_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    if (path == NULL || path_size == 0U) {
        return MANO_OK;
    }

    const mano_log_level_t level =
        required ? MANO_LOG_LEVEL_ERROR : MANO_LOG_LEVEL_WARNING;

    if (memchr(path, '\0', path_size) != NULL) {
        return MANO_ERR_INVALID;
    }

    char *terminated = (char *)malloc(path_size + 1U);

    if (terminated == NULL) {
        return MANO_ERR_ALLOC;
    }

    memcpy(terminated, path, path_size);
    terminated[path_size] = '\0';

    mano_bytes_result_t bytes = mano_file_io_read(terminated, path_size);

    if (bytes.status != MANO_OK || bytes.size == 0U) {
        mano_log_message_args(level, "logFontUnreadable", terminated);
        free(terminated);
        free(bytes.data);
        return MANO_OK;
    }

    mano_font_blob_t *blob =
        (mano_font_blob_t *)malloc(sizeof(mano_font_blob_t));

    if (blob == NULL) {
        free(terminated);
        free(bytes.data);
        return MANO_ERR_ALLOC;
    }

    blob->bytes = (uint8_t *)bytes.data;
    blob->size = bytes.size;

    free(terminated);
    *out = blob;
    return MANO_OK;
}
