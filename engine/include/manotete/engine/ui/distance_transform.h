#ifndef MANO_ENGINE_UI_DISTANCE_TRANSFORM_H
#define MANO_ENGINE_UI_DISTANCE_TRANSFORM_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// The stand-in for infinity a squared-distance plane starts from: finite so a
/// texel no covered pixel reaches still computes, and far beyond any extent the
/// field is built for.
#define MANO_DISTANCE_FAR_AWAY 1.0e9F

/// Scratch space one plane transformation reuses for every line it visits, so
/// a plane of many lines allocates its working buffers once instead of per
/// line. All three buffers are `malloc`ed and owned by the scratch.
typedef struct mano_distance_scratch {
    float *line;
    int *hull;
    float *bounds;
    size_t capacity;
} mano_distance_scratch_t;

/// One strided line of the plane: where it starts, how far its neighbours sit
/// apart, and how many values it takes in; one value so the three offsets are
/// never handed over in the wrong order.
typedef struct mano_distance_line {
    size_t from;
    size_t step;
    size_t count;
} mano_distance_line_t;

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
