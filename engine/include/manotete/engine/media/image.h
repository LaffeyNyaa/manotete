#ifndef MANO_ENGINE_MEDIA_IMAGE_H
#define MANO_ENGINE_MEDIA_IMAGE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/image_types.h"

/// A decoded RGBA8 image in CPU memory. The handle is opaque and owns its
/// pixel block: four tightly packed bytes per texel in straight alpha order,
/// rows from top to bottom.
typedef struct mano_image mano_image_t;

/// Creates an image whose pixels are all zero.
/// @param width Image width in pixels; must be positive.
/// @param height Image height in pixels; must be positive.
/// @param out Receives the new handle on success and is set to NULL on
/// failure; release it with `mano_image_destroy`.
/// @return OK, ERR_INVALID for a NULL `out` or a non-positive dimension,
/// ERR_RANGE when the pixel byte count overflows, or ERR_ALLOC.
mano_status_t mano_image_create(int width, int height, mano_image_t **out);

/// Creates an image holding a copy of `pixels`.
/// @param pixels Tightly packed RGBA8 rows, `width * height` texels; the call
/// copies them and keeps no pointer.
/// @param size Byte count of `pixels`, which must equal `width * height * 4`
/// for the `extent`.
/// @param extent Image width and height in pixels; both must be positive.
/// @param out Receives the new handle on success and is set to NULL on
/// failure.
/// @return OK, ERR_INVALID for a NULL `pixels` or `out` or a non-positive
/// extent side, ERR_RANGE when the byte count overflows or does not match the
/// extent, or ERR_ALLOC.
mano_status_t mano_image_create_copy(const uint8_t *pixels, size_t size,
                                     mano_image_extent_t extent,
                                     mano_image_t **out);

/// Creates an independent copy of `source`.
/// @param source Image to copy; must not be NULL.
/// @param out Receives the new handle on success and is set to NULL on
/// failure.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_ALLOC.
mano_status_t mano_image_clone(const mano_image_t *source, mano_image_t **out);

/// Releases `image` and its pixel block; NULL is a no-op.
void mano_image_destroy(mano_image_t *image);

/// @return The width in pixels, or 0 for NULL.
int mano_image_width(const mano_image_t *image);

/// @return The height in pixels, or 0 for NULL.
int mano_image_height(const mano_image_t *image);

/// @return The byte count of the pixel block, `width * height * 4`, or 0 for
/// NULL.
size_t mano_image_size(const mano_image_t *image);

/// @return A writable pointer to the pixel block, or NULL for NULL.
uint8_t *mano_image_pixels(mano_image_t *image);

/// @return A borrowed read-only pointer to the pixel block, or NULL for NULL.
const uint8_t *mano_image_const_pixels(const mano_image_t *image);

/// Replaces the pixel block with `pixels`, taking ownership of it on success.
/// This is the hand-off the resizer uses after producing a resampled surface.
/// @param image Image to update.
/// @param pixels Block allocated with `malloc` holding `width * height * 4`
/// bytes for the `extent`; on success the image frees it in `destroy`, on
/// failure the caller still owns it.
/// @param extent New width and height in pixels; both must be positive.
/// @return OK, ERR_INVALID for a NULL image or block or a non-positive
/// extent side, or ERR_RANGE when the pixel byte count overflows.
mano_status_t mano_image_take_pixels(mano_image_t *image, uint8_t *pixels,
                                     mano_image_extent_t extent);

/// Reads and decodes an image file. WebP bytes decode through libwebp and
/// every other format through stb_image, always to straight-alpha RGBA8. A
/// failed read logs `logImageFileReadFailed` and a failed decode logs
/// `logImageDecodeFailed`, both as a warning naming `path`.
/// @param path Borrowed file path.
/// @param path_size Byte count of `path`.
/// @param out Receives the decoded image on success and is set to NULL on
/// failure.
/// @return OK, ERR_INVALID for a NULL `out` or empty path, ERR_ALLOC,
/// ERR_NOT_FOUND or ERR_IO from the read, ERR_RANGE for an oversized file, or
/// ERR_PARSE when the bytes are not a supported image.
mano_status_t mano_image_load(const char *path, size_t path_size,
                              mano_image_t **out);

/// Decodes an image from memory: WebP bytes through libwebp, any other
/// stb_image format through stb_image, always to straight-alpha RGBA8.
/// Unlike `load`, this logs nothing.
/// @param bytes Borrowed encoded bytes; must hold at least one byte.
/// @param size Byte count of `bytes`.
/// @param out Receives the decoded image on success and is set to NULL on
/// failure.
/// @return OK, ERR_INVALID for a NULL `out` or a NULL data pointer with a
/// non-zero size, ERR_RANGE when the byte count exceeds the decoders' limit,
/// ERR_PARSE when the bytes are not a supported image, or ERR_ALLOC.
mano_status_t mano_image_decode(const uint8_t *bytes, size_t size,
                                mano_image_t **out);

/// Encodes the image as lossy WebP and writes it to `path`.
/// @param image Image holding pixels.
/// @param path Borrowed destination path; the parent directory must exist.
/// @param quality WebP quality from 0 (smallest) to 100 (best).
/// @return OK, ERR_INVALID for a NULL argument or an empty path, ERR_STATE
/// when the image holds no pixels or the encoder rejects it, ERR_RANGE when
/// the width cannot be expressed as a byte stride, or the write's status.
mano_status_t mano_image_save_webp(const mano_image_t *image, const char *path,
                                   size_t path_size, float quality);

/// Scales the image down so its longer side is at most `max_long_edge`,
/// preserving aspect ratio and rounding the shorter side; neither side drops
/// below one pixel. An image already within the bound is left untouched.
/// @param image Image to rescale in place; must already hold pixels.
/// @param max_long_edge Maximum length of the longer side; must be positive.
/// @return OK, ERR_INVALID for a NULL image or non-positive `max_long_edge`,
/// ERR_STATE when the image holds no pixels, ERR_ALLOC, ERR_RANGE, or the
/// resampler's status; the image is untouched on failure.
mano_status_t mano_image_scale_to_fit(mano_image_t *image, int max_long_edge);

/// Rescales the image to a square of `size` by `size` pixels.
/// @param image Image to rescale in place; must already hold pixels.
/// @param size Side length of the output square; must be positive.
/// @return OK, ERR_INVALID for a NULL image or non-positive `size`, ERR_STATE
/// when the image holds no pixels, ERR_ALLOC, ERR_RANGE, or the resampler's
/// status; the image is untouched on failure.
mano_status_t mano_image_scale_to_square(mano_image_t *image, int size);

/// Multiplies RGB by alpha in place, for upload into the premultiplied UI
/// pipeline. Decoded images are straight alpha. Each colour channel rounds to
/// nearest as `(value * alpha + 127) / 255`; alpha itself is kept. NULL is a
/// no-op.
void mano_image_premultiply_alpha(mano_image_t *image);

#endif // MANO_ENGINE_MEDIA_IMAGE_H
