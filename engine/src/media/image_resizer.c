#include "manotete/engine/media/image_resizer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <stb/stb_image_resize2.h>

// Bytes per texel of the straight-alpha RGBA8 layout the resizer works on.
#define MANO_IMAGE_RESIZER_CHANNELS 4U

// Byte count of a `width` by `height` RGBA8 block; a non-positive side is
// invalid and a product that would wrap is out of range.
static mano_status_t resizer_bytes(int width, int height, size_t *out) {
    if (width <= 0 || height <= 0) {
        return MANO_ERR_INVALID;
    }

    const size_t pixels = (size_t)width * (size_t)height;

    if (pixels > (SIZE_MAX / MANO_IMAGE_RESIZER_CHANNELS)) {
        return MANO_ERR_RANGE;
    }

    *out = pixels * MANO_IMAGE_RESIZER_CHANNELS;
    return MANO_OK;
}

// Runs stb's resizer over one whole RGBA8 surface. The layouts stay
// `STBIR_4CHANNEL` and the data type `STBIR_TYPE_UINT8` so the stored bytes
// interpolate independently, `STBIR_EDGE_CLAMP` repeats the outermost texel
// and `STBIR_FILTER_TRIANGLE` widens to the source footprint when shrinking.
static bool resize_into(const uint8_t *source, int source_width,
                        int source_height, uint8_t *target, int target_width,
                        int target_height) {
    void *const resized =
        stbir_resize(source, source_width, source_height, 0, target,
                     target_width, target_height, 0, STBIR_4CHANNEL,
                     STBIR_TYPE_UINT8, STBIR_EDGE_CLAMP, STBIR_FILTER_TRIANGLE);

    return resized != NULL;
}

mano_status_t mano_image_resizer_resample(const uint8_t *source,
                                          size_t source_size,
                                          mano_image_extent_t source_extent,
                                          uint8_t *target, size_t target_size,
                                          mano_image_extent_t target_extent) {
    if (source == NULL || target == NULL) {
        return MANO_ERR_INVALID;
    }

    size_t source_bytes = 0U;

    mano_status_t status =
        resizer_bytes(source_extent.width, source_extent.height, &source_bytes);

    if (status != MANO_OK) {
        return status;
    }

    size_t target_bytes = 0U;

    status =
        resizer_bytes(target_extent.width, target_extent.height, &target_bytes);

    if (status != MANO_OK) {
        return status;
    }

    if (source_size != source_bytes || target_size != target_bytes) {
        return MANO_ERR_RANGE;
    }

    if (!resize_into(source, source_extent.width, source_extent.height, target,
                     target_extent.width, target_extent.height)) {
        return MANO_ERR_STATE;
    }

    return MANO_OK;
}

mano_status_t mano_image_resizer_resize(mano_image_t *target,
                                        mano_image_extent_t extent) {
    if (target == NULL) {
        return MANO_ERR_INVALID;
    }

    size_t target_bytes = 0U;

    const mano_status_t sized =
        resizer_bytes(extent.width, extent.height, &target_bytes);

    if (sized != MANO_OK) {
        return sized;
    }

    const size_t current_size = mano_image_size(target);

    if (current_size == 0U) {
        return MANO_ERR_STATE;
    }

    if (extent.width == mano_image_width(target) &&
        extent.height == mano_image_height(target)) {
        return MANO_OK;
    }

    uint8_t *resized = malloc(target_bytes);

    if (resized == NULL) {
        return MANO_ERR_ALLOC;
    }

    const bool done = resize_into(
        mano_image_const_pixels(target), mano_image_width(target),
        mano_image_height(target), resized, extent.width, extent.height);

    if (!done) {
        free(resized);
        return MANO_ERR_STATE;
    }

    // The image takes ownership of the fresh block and releases the old one.
    return mano_image_take_pixels(target, resized, extent);
}
