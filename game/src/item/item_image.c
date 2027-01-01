#include "manotete/game/item/item_image.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/item/item.h"

#define WEBP_HEADER_BYTES 12U
#define MAX_WEBP_EDGE 16383
#define OUTPUT_QUALITY 85.0F

static bool is_webp_file(const char *path, size_t path_size) {
    uint8_t header[WEBP_HEADER_BYTES] = {0};

    if (mano_file_io_read_range(path, path_size, 0U, header, sizeof(header)) !=
        MANO_OK) {
        return false;
    }

    return header[0] == 'R' && header[1] == 'I' && header[2] == 'F' &&
           header[3] == 'F' && header[8] == 'W' && header[9] == 'E' &&
           header[10] == 'B' && header[11] == 'P';
}

// The engine media image API is reached only here, so a rename there changes
// one function.
static mano_status_t normalize_image(const char *source, size_t source_size,
                                     const char *output, size_t output_size) {
    mano_image_t *image = NULL;

    const mano_status_t loaded = mano_image_load(source, source_size, &image);

    if (loaded != MANO_OK) {
        return loaded;
    }

    if (image == NULL) {
        return MANO_ERR_STATE;
    }

    const int width = mano_image_width(image);
    const int height = mano_image_height(image);
    int edge = width > height ? width : height;

    if (edge > MAX_WEBP_EDGE) {
        edge = MAX_WEBP_EDGE;
    }

    mano_status_t status = MANO_ERR_RANGE;

    while (edge > 0) {
        // Each retry scales a fresh copy, so the original stays intact for the
        // next, smaller attempt.
        mano_image_t *scaled = NULL;

        const mano_status_t cloned = mano_image_clone(image, &scaled);

        if (cloned != MANO_OK) {
            status = cloned;
            break;
        }

        if (scaled == NULL) {
            status = MANO_ERR_STATE;
            break;
        }

        const mano_status_t scaled_status =
            mano_image_scale_to_fit(scaled, edge);

        const mano_status_t saved_status =
            scaled_status == MANO_OK
                ? mano_image_save_webp(scaled, output, output_size,
                                       OUTPUT_QUALITY)
                : scaled_status;

        mano_image_destroy(scaled);

        if (saved_status != MANO_OK) {
            status = saved_status;
            break;
        }

        uint64_t size = 0U;

        const mano_status_t sized =
            mano_file_io_size(output, output_size, &size);

        if (sized != MANO_OK) {
            status = sized;
            break;
        }

        if (size > 0U && size <= (uint64_t)MANO_ITEM_IMAGE_LIMIT) {
            status = MANO_OK;
            break;
        }

        if (edge <= 1) {
            // Even the smallest scale overshoots the limit; leave no partial
            // output behind and report the size as out of range.
            (void)mano_file_io_remove(output, output_size);
            status = MANO_ERR_RANGE;
            break;
        }

        edge = edge * 3 / 4;

        if (edge < 1) {
            edge = 1;
        }
    }

    mano_image_destroy(image);
    return status;
}

mano_status_t mano_item_prepare_image(const char *source_path,
                                      size_t source_size,
                                      const char *output_path,
                                      size_t output_size) {
    if (source_path == NULL || output_path == NULL) {
        return MANO_ERR_INVALID;
    }

    uint64_t source_bytes = 0U;

    if (mano_file_io_size(source_path, source_size, &source_bytes) == MANO_OK &&
        source_bytes > 0U && source_bytes <= (uint64_t)MANO_ITEM_IMAGE_LIMIT &&
        is_webp_file(source_path, source_size)) {
        if (source_size == output_size &&
            memcmp(source_path, output_path, source_size) == 0) {
            return MANO_OK;
        }

        const mano_file_path_pair_t pair = {source_path, source_size,
                                            output_path, output_size};

        return mano_file_io_copy_stream(&pair);
    }

    return normalize_image(source_path, source_size, output_path, output_size);
}
