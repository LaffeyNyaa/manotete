#ifndef MANO_ENGINE_UI_DISTANCE_TRANSFORM_TYPES_H
#define MANO_ENGINE_UI_DISTANCE_TRANSFORM_TYPES_H

#include <stddef.h>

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

#endif // MANO_ENGINE_UI_DISTANCE_TRANSFORM_TYPES_H
