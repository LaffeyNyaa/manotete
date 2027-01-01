#include "manotete/engine/media/image.h"

#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <stb/stb_image.h>
#include <webp/decode.h>
#include <webp/encode.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/log_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/media/image_resizer.h"
#include "manotete/engine/platform/file_io.h"

#include "locales_embedded.h"

// Bytes per texel of the straight-alpha RGBA8 layout every image uses.
#define MANO_IMAGE_CHANNELS 4U

#define MANO_IMAGE_WEBP_QUALITY_MAX 100.0F

struct mano_image {
    uint8_t *pixels;
    size_t size;
    int width;
    int height;
};

// Byte count of an RGBA8 block of `extent`. The product is computed in
// `size_t` so a large but valid extent fails with ERR_RANGE instead of
// wrapping.
static mano_status_t pixel_bytes(mano_image_extent_t extent, size_t *out) {
    if (extent.width <= 0 || extent.height <= 0) {
        return MANO_ERR_INVALID;
    }

    const size_t pixels = (size_t)extent.width * (size_t)extent.height;

    if (pixels > (SIZE_MAX / MANO_IMAGE_CHANNELS)) {
        return MANO_ERR_RANGE;
    }

    *out = pixels * MANO_IMAGE_CHANNELS;
    return MANO_OK;
}

// Copies one block byte by byte; the loop keeps the destination and source
// lengths explicit with no library call to audit.
static void copy_bytes(uint8_t *target, const uint8_t *source, size_t size) {
    for (size_t index = 0U; index < size; ++index) {
        target[index] = source[index];
    }
}

// Wraps a fresh block in a handle, taking ownership of `pixels`; the block is
// released when the extent is rejected or the handle cannot be allocated, so
// no path leaks it.
static mano_status_t wrap_pixels(uint8_t *pixels, mano_image_extent_t extent,
                                 mano_image_t **out) {
    size_t size = 0U;

    const mano_status_t sized = pixel_bytes(extent, &size);

    if (sized != MANO_OK) {
        free(pixels);
        return sized;
    }

    mano_image_t *image = malloc(sizeof(*image));

    if (image == NULL) {
        free(pixels);
        return MANO_ERR_ALLOC;
    }

    image->pixels = pixels;
    image->size = size;
    image->width = extent.width;
    image->height = extent.height;
    *out = image;
    return MANO_OK;
}

static bool is_webp(const uint8_t *bytes, size_t size) {
    if (size < 12U) {
        return false;
    }

    const bool riff = memcmp(bytes, "RIFF", 4U) == 0;
    const bool webp = memcmp(bytes + 8U, "WEBP", 4U) == 0;

    if (!riff) {
        return false;
    }

    return webp;
}

static mano_status_t decode_memory(const uint8_t *bytes, size_t size,
                                   mano_image_t **out) {
    if (bytes == NULL || size == 0U) {
        return MANO_ERR_INVALID;
    }

    if (size > (size_t)INT_MAX) {
        return MANO_ERR_RANGE;
    }

    int width = 0;
    int height = 0;
    uint8_t *decoded = NULL;
    const bool webp = is_webp(bytes, size);

    if (webp) {
        decoded = WebPDecodeRGBA(bytes, size, &width, &height);
    } else {
        int channels = 0;

        decoded = stbi_load_from_memory(bytes, (int)size, &width, &height,
                                        &channels, STBI_rgb_alpha);
    }

    if (decoded == NULL) {
        return MANO_ERR_PARSE;
    }

    const mano_image_extent_t extent = {width, height};
    size_t pixel_count = 0U;

    const mano_status_t ranged = width > 0 && height > 0
                                     ? pixel_bytes(extent, &pixel_count)
                                     : MANO_ERR_PARSE;

    uint8_t *pixels = ranged == MANO_OK ? malloc(pixel_count) : NULL;

    if (pixels != NULL) {
        copy_bytes(pixels, decoded, pixel_count);
    }

    // The decoder's block has its own allocator, which differs between libwebp
    // and stb, so it is always handed back to the decoder that produced it.
    if (webp) {
        WebPFree(decoded);
    } else {
        stbi_image_free(decoded);
    }

    if (ranged != MANO_OK) {
        return ranged;
    }

    if (pixels == NULL) {
        return MANO_ERR_ALLOC;
    }

    return wrap_pixels(pixels, extent, out);
}

mano_status_t mano_image_create(int width, int height, mano_image_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    const mano_image_extent_t extent = {width, height};
    size_t size = 0U;

    const mano_status_t ranged = pixel_bytes(extent, &size);

    if (ranged != MANO_OK) {
        return ranged;
    }

    uint8_t *pixels = calloc(1U, size);

    if (pixels == NULL) {
        return MANO_ERR_ALLOC;
    }

    return wrap_pixels(pixels, extent, out);
}

mano_status_t mano_image_create_copy(const uint8_t *pixels, size_t size,
                                     mano_image_extent_t extent,
                                     mano_image_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    if (pixels == NULL) {
        return MANO_ERR_INVALID;
    }

    size_t expected = 0U;

    const mano_status_t ranged = pixel_bytes(extent, &expected);

    if (ranged != MANO_OK) {
        return ranged;
    }

    if (size != expected) {
        return MANO_ERR_RANGE;
    }

    uint8_t *copy = malloc(expected);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    copy_bytes(copy, pixels, expected);
    return wrap_pixels(copy, extent, out);
}

mano_status_t mano_image_clone(const mano_image_t *source, mano_image_t **out) {
    if (source == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    const mano_image_extent_t extent = {
        source->width,
        source->height,
    };

    return mano_image_create_copy(source->pixels, source->size, extent, out);
}

void mano_image_destroy(mano_image_t *image) {
    if (image == NULL) {
        return;
    }

    free(image->pixels);
    free(image);
}

int mano_image_width(const mano_image_t *image) {
    return image == NULL ? 0 : image->width;
}

int mano_image_height(const mano_image_t *image) {
    return image == NULL ? 0 : image->height;
}

size_t mano_image_size(const mano_image_t *image) {
    return image == NULL ? 0U : image->size;
}

uint8_t *mano_image_pixels(mano_image_t *image) {
    return image == NULL ? NULL : image->pixels;
}

const uint8_t *mano_image_const_pixels(const mano_image_t *image) {
    return image == NULL ? NULL : image->pixels;
}

mano_status_t mano_image_take_pixels(mano_image_t *image, uint8_t *pixels,
                                     mano_image_extent_t extent) {
    if (image == NULL || pixels == NULL) {
        return MANO_ERR_INVALID;
    }

    size_t size = 0U;

    const mano_status_t ranged = pixel_bytes(extent, &size);

    if (ranged != MANO_OK) {
        return ranged;
    }

    free(image->pixels);
    image->pixels = pixels;
    image->size = size;
    image->width = extent.width;
    image->height = extent.height;
    return MANO_OK;
}

mano_status_t mano_image_decode(const uint8_t *bytes, size_t size,
                                mano_image_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;
    return decode_memory(bytes, size, out);
}

// The log templates take a `%s`, which needs a NUL-terminated text, while a
// borrowed path arrives as a counted pair; this copies it into a temporary
// terminated buffer that the caller frees. A failed copy skips the log rather
// than dropping the caller's error status.
static void log_image_warning(const char *key, const char *path,
                              size_t path_size) {
    if (path == NULL || path_size > (SIZE_MAX - 1U)) {
        return;
    }

    char *text = malloc(path_size + 1U);

    if (text == NULL) {
        return;
    }

    memcpy(text, path, path_size);
    text[path_size] = '\0';
    mano_log_message_args(MANO_LOG_LEVEL_WARNING, key, text);
    free(text);
}

mano_status_t mano_image_load(const char *path, size_t path_size,
                              mano_image_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    if (path == NULL || path_size == 0U) {
        return MANO_ERR_INVALID;
    }

    const mano_bytes_result_t loaded = mano_file_io_read(path, path_size);

    if (loaded.status != MANO_OK) {
        log_image_warning(mano_i18n_embedded_key_logImageFileReadFailed, path,
                          path_size);

        free(loaded.data);
        return loaded.status;
    }

    const mano_status_t decoded = decode_memory(loaded.data, loaded.size, out);

    free(loaded.data);

    if (decoded != MANO_OK) {
        log_image_warning(mano_i18n_embedded_key_logImageDecodeFailed, path,
                          path_size);
    }

    return decoded;
}

mano_status_t mano_image_save_webp(const mano_image_t *image, const char *path,
                                   size_t path_size, float quality) {
    if (image == NULL || path == NULL || path_size == 0U) {
        return MANO_ERR_INVALID;
    }

    if (image->pixels == NULL || image->size == 0U || image->width <= 0 ||
        image->height <= 0) {
        return MANO_ERR_STATE;
    }

    if (image->width > (INT_MAX / (int)MANO_IMAGE_CHANNELS)) {
        return MANO_ERR_RANGE;
    }

    if (quality < 0.0F || quality > MANO_IMAGE_WEBP_QUALITY_MAX) {
        return MANO_ERR_INVALID;
    }

    uint8_t *encoded = NULL;

    const size_t size =
        WebPEncodeRGBA(image->pixels, image->width, image->height,
                       image->width * 4, quality, &encoded);

    if (size == 0U || encoded == NULL) {
        WebPFree(encoded);
        return MANO_ERR_STATE;
    }

    const mano_status_t written =
        mano_file_io_write(path, path_size, encoded, size);

    WebPFree(encoded);
    return written;
}

mano_status_t mano_image_scale_to_fit(mano_image_t *image, int max_long_edge) {
    if (image == NULL || max_long_edge <= 0) {
        return MANO_ERR_INVALID;
    }

    if (image->pixels == NULL || image->size == 0U) {
        return MANO_ERR_STATE;
    }

    const int long_edge =
        image->width > image->height ? image->width : image->height;

    if (long_edge <= max_long_edge) {
        return MANO_OK;
    }

    const float scale = (float)max_long_edge / (float)long_edge;

    const int scaled_width = (int)lround((double)((float)image->width * scale));

    const int scaled_height =
        (int)lround((double)((float)image->height * scale));

    const mano_image_extent_t extent = {
        scaled_width > 1 ? scaled_width : 1,
        scaled_height > 1 ? scaled_height : 1,
    };

    return mano_image_resizer_resize(image, extent);
}

mano_status_t mano_image_scale_to_square(mano_image_t *image, int size) {
    if (image == NULL || size <= 0) {
        return MANO_ERR_INVALID;
    }

    if (image->pixels == NULL || image->size == 0U) {
        return MANO_ERR_STATE;
    }

    const mano_image_extent_t extent = {size, size};

    return mano_image_resizer_resize(image, extent);
}

void mano_image_premultiply_alpha(mano_image_t *image) {
    if (image == NULL || image->pixels == NULL) {
        return;
    }

    for (size_t index = 0U; index + 3U < image->size; index += 4U) {
        const uint32_t alpha = image->pixels[index + 3U];

        for (size_t channel = 0U; channel < 3U; ++channel) {
            image->pixels[index + channel] =
                (uint8_t)((((uint32_t)image->pixels[index + channel] * alpha) +
                           127U) /
                          255U);
        }
    }
}
