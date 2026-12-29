#ifndef MANO_ENGINE_MEDIA_IMAGE_RESIZER_H
#define MANO_ENGINE_MEDIA_IMAGE_RESIZER_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/image.h"
#include "manotete/engine/media/image_types.h"

/// Resamples a whole RGBA8 surface through stb's resizer.
///
/// `STBIR_FILTER_TRIANGLE` is the bilinear kernel of that header: on
/// upsampling it weights the two texels a target index straddles exactly like
/// the 2x2 tap this replaced, and on downsampling it widens to the source
/// footprint instead of reading past it, so a shrink averages every texel it
/// covers.
///
/// The layout stays `STBIR_4CHANNEL` rather than `STBIR_RGBA`: only an
/// alpha-aware layout makes stb weight colour by alpha, and these are straight
/// alpha texels whose four channels interpolate independently.
/// `STBIR_TYPE_UINT8` keeps the stored sRGB bytes as they are, and a clamped
/// edge repeats the outermost texel of a row or column.
/// @param source Pixels of the source surface, four bytes per texel.
/// @param source_size Byte count of `source`.
/// @param source_extent Extent those pixels describe; both sides positive.
/// @param target Receives the resampled surface; it must hold exactly
/// `target_extent.width * target_extent.height * 4` bytes.
/// @param target_size Byte count of `target`.
/// @param target_extent Extent to resample to; both sides positive.
/// @return OK, ERR_INVALID for a NULL pointer or a non-positive side,
/// ERR_RANGE when a buffer's byte count overflows or does not match its
/// extent, or ERR_STATE when stb rejects the request.
mano_status_t mano_image_resizer_resample(const uint8_t *source,
                                          size_t source_size,
                                          mano_image_extent_t source_extent,
                                          uint8_t *target, size_t target_size,
                                          mano_image_extent_t target_extent);

/// Rescales `target` in place to `extent`, leaving it untouched when the
/// resample fails. An image already at that extent keeps its pixels as they
/// are.
/// @param target Image to rescale; must already hold pixels.
/// @param extent Extent to rescale to; both sides positive.
/// @return OK, ERR_INVALID for a NULL image or a non-positive side, ERR_STATE
/// when `target` holds no pixels or stb rejects the request, ERR_ALLOC when
/// the resampled buffer cannot be allocated, or ERR_RANGE when the output
/// byte count overflows.
mano_status_t mano_image_resizer_resize(mano_image_t *target,
                                        mano_image_extent_t extent);

#endif // MANO_ENGINE_MEDIA_IMAGE_RESIZER_H
