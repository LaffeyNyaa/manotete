#ifndef MANO_ENGINE_UI_DISTANCE_TRANSFORM_H
#define MANO_ENGINE_UI_DISTANCE_TRANSFORM_H

#include "manotete/engine/core/status.h"
#include "manotete/engine/ui/distance_transform_types.h"

/// The stand-in for infinity a squared-distance plane starts from: finite so a
/// texel no covered pixel reaches still computes, and far beyond any extent the
/// field is built for.
#define MANO_DISTANCE_FAR_AWAY 1.0e9F

/// Zeroes the scratch so a stack-allocated one can be passed straight in.
void mano_distance_scratch_init(mano_distance_scratch_t *scratch);

/// Releases the scratch buffers and zeroes the scratch; NULL is a no-op.
void mano_distance_scratch_release(mano_distance_scratch_t *scratch);

/// Transforms one strided line of the plane in place, solving the lower
/// envelope of parabolas along the line so a plane costs linear work per line
/// rather than a search over every pair of texels.
/// @param values Plane the line belongs to.
/// @param line Where the line starts, its stride and its length.
/// @param scratch Scratch the caller reuses across the lines of one plane.
/// @return OK, ERR_ALLOC when the scratch buffers cannot grow, or ERR_INVALID
/// for a NULL argument.
mano_status_t mano_distance_transform_line(float *values,
                                           mano_distance_line_t line,
                                           mano_distance_scratch_t *scratch);

/// Transforms a whole `width` by `height` plane in place, one line down each
/// axis, so the result is the exact squared Euclidean distance to the nearest
/// zero.
/// @param values Squared distances of the plane, row-major.
/// @param width Texels per row.
/// @param height Rows in the plane.
/// @return OK, ERR_ALLOC when the scratch space cannot be allocated, or
/// ERR_INVALID for a NULL plane with a positive extent.
mano_status_t mano_distance_transform_plane(float *values, int width,
                                            int height);

#endif // MANO_ENGINE_UI_DISTANCE_TRANSFORM_H
