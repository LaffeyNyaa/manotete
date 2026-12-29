#ifndef MANO_ENGINE_UI_SDF_FIELD_H
#define MANO_ENGINE_UI_SDF_FIELD_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/types.h"

/// A distance field of one glyph image: the outline sits at the middle byte and
/// the distance falls to zero `spread` texels away from it on either side.
/// `texels` is `malloc`ed with `width * height` bytes and owned by the field.
typedef struct mano_distance_field {
    int width;
    int height;
    uint8_t *texels;
} mano_distance_field_t;

/// Zeroes `field` so a stack-allocated one can be passed straight in.
void mano_distance_field_init(mano_distance_field_t *field);

/// Releases the texel buffer and zeroes `field`; NULL is a no-op.
void mano_distance_field_release(mano_distance_field_t *field);

/// Builds an 8-bit signed distance field from an 8-bit coverage bitmap, one
/// byte per texel.
/// @param coverage Coverage bytes, row-major; a negative `texels` axis reads as
/// no texels at all and leaves the field zero-filled.
/// @param coverage_size Byte count of `coverage`.
/// @param texels Width and height of the plane in texels.
/// @param spread How many texels of space on each side the field describes.
/// @param out Receives the field, its `texels` allocated by the callee.
/// @return OK, ERR_ALLOC when the texel buffer or scratch space cannot be
/// allocated, or ERR_INVALID for a NULL `out`.
mano_status_t mano_build_distance_field(const uint8_t *coverage,
                                        size_t coverage_size,
                                        mano_pixel_extent_t texels, int spread,
                                        mano_distance_field_t *out);

#endif // MANO_ENGINE_UI_SDF_FIELD_H
