#include "manotete/engine/ui/distance_transform.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

void mano_distance_scratch_init(mano_distance_scratch_t *scratch) {
    if (scratch == NULL) {
        return;
    }

    scratch->line = NULL;
    scratch->hull = NULL;
    scratch->bounds = NULL;
    scratch->capacity = 0U;
}

void mano_distance_scratch_release(mano_distance_scratch_t *scratch) {
    if (scratch == NULL) {
        return;
    }

    free(scratch->line);
    free(scratch->hull);
    free(scratch->bounds);
    mano_distance_scratch_init(scratch);
}

static bool mano_distance_reserve(mano_distance_scratch_t *scratch,
                                  size_t count) {
    if (count <= scratch->capacity) {
        return true;
    }

    float *line = (float *)realloc(scratch->line, count * sizeof(float));

    if (line == NULL) {
        return false;
    }

    scratch->line = line;

    int *hull = (int *)realloc(scratch->hull, count * sizeof(int));

    if (hull == NULL) {
        return false;
    }

    scratch->hull = hull;

    float *bounds =
        (float *)realloc(scratch->bounds, (count + 1U) * sizeof(float));

    if (bounds == NULL) {
        return false;
    }

    scratch->bounds = bounds;
    scratch->capacity = count;

    return true;
}

mano_status_t mano_distance_transform_line(float *values,
                                           mano_distance_line_t line,
                                           mano_distance_scratch_t *scratch) {
    if (scratch == NULL || (values == NULL && line.count > 0U)) {
        return MANO_ERR_INVALID;
    }

    const size_t count = line.count;

    if (count == 0U) {
        return MANO_OK;
    }

    if (!mano_distance_reserve(scratch, count)) {
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0; index < count; ++index) {
        scratch->line[index] = values[line.from + (index * line.step)];
    }

    int last = 0;
    scratch->hull[0] = 0;
    scratch->bounds[0] = -MANO_DISTANCE_FAR_AWAY;
    scratch->bounds[1] = MANO_DISTANCE_FAR_AWAY;

    for (size_t cursor = 1U; cursor < count; ++cursor) {
        const float position = (float)cursor;
        const float candidate = scratch->line[cursor] + (position * position);
        float boundary = 0.0F;

        for (;;) {
            const float anchor = (float)scratch->hull[last];

            const float anchor_value =
                scratch->line[scratch->hull[last]] + (anchor * anchor);

            boundary = (candidate - anchor_value) /
                       ((2.0F * position) - (2.0F * anchor));

            if (boundary > scratch->bounds[last] || last == 0) {
                break;
            }

            --last;
        }

        ++last;
        scratch->hull[last] = (int)cursor;
        scratch->bounds[last] = boundary;
        scratch->bounds[last + 1] = MANO_DISTANCE_FAR_AWAY;
    }

    last = 0;

    for (size_t cursor = 0U; cursor < count; ++cursor) {
        const float position = (float)cursor;

        while (scratch->bounds[last + 1] < position) {
            ++last;
        }

        const float delta = position - (float)scratch->hull[last];

        values[line.from + (cursor * line.step)] =
            (delta * delta) + scratch->line[scratch->hull[last]];
    }

    return MANO_OK;
}

mano_status_t mano_distance_transform_plane(float *values, int width,
                                            int height) {
    if (width <= 0 || height <= 0) {
        return MANO_OK;
    }

    if (values == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_distance_scratch_t state;
    mano_distance_scratch_init(&state);

    mano_status_t status = MANO_OK;

    for (int row = 0; row < height && status == MANO_OK; ++row) {
        const mano_distance_line_t line = {
            (size_t)row * (size_t)width,
            1U,
            (size_t)width,
        };

        status = mano_distance_transform_line(values, line, &state);
    }

    for (int column = 0; column < width && status == MANO_OK; ++column) {
        const mano_distance_line_t line = {
            (size_t)column,
            (size_t)width,
            (size_t)height,
        };

        status = mano_distance_transform_line(values, line, &state);
    }

    mano_distance_scratch_release(&state);
    return status;
}
