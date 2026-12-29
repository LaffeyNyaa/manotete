#include "manotete/engine/ui/sdf_field.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/distance_transform.h"

void mano_distance_field_init(mano_distance_field_t *field) {
    if (field == NULL) {
        return;
    }

    field->width = 0;
    field->height = 0;
    field->texels = NULL;
}

void mano_distance_field_release(mano_distance_field_t *field) {
    if (field == NULL) {
        return;
    }

    free(field->texels);
    mano_distance_field_init(field);
}

mano_status_t mano_build_distance_field(const uint8_t *coverage,
                                        size_t coverage_size,
                                        mano_pixel_extent_t texels, int spread,
                                        mano_distance_field_t *out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_distance_field_init(out);

    // A negative extent would wrap through the unsigned multiply into an
    // allocation nobody can satisfy, so a hostile plane has no extent at all.
    const int width = texels.width > 0 ? texels.width : 0;
    const int height = texels.height > 0 ? texels.height : 0;

    out->width = width;
    out->height = height;

    const size_t count = (size_t)width * (size_t)height;

    if (count == 0U) {
        return MANO_OK;
    }

    uint8_t *field_texels = (uint8_t *)calloc(count, sizeof(uint8_t));

    if (field_texels == NULL) {
        return MANO_ERR_ALLOC;
    }

    out->texels = field_texels;

    if (spread <= 0 || coverage == NULL || coverage_size < count) {
        return MANO_OK;
    }

    float *to_covered = (float *)malloc(count * sizeof(float));
    float *to_uncovered = (float *)malloc(count * sizeof(float));

    if (to_covered == NULL || to_uncovered == NULL) {
        free(to_covered);
        free(to_uncovered);
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0; index < count; ++index) {
        const bool covered = coverage[index] >= 128U;
        to_covered[index] = covered ? 0.0F : MANO_DISTANCE_FAR_AWAY;
        to_uncovered[index] = covered ? MANO_DISTANCE_FAR_AWAY : 0.0F;
    }

    mano_status_t status =
        mano_distance_transform_plane(to_covered, width, height);

    if (status == MANO_OK) {
        status = mano_distance_transform_plane(to_uncovered, width, height);
    }

    if (status != MANO_OK) {
        free(to_covered);
        free(to_uncovered);
        return status;
    }

    const float unit = 127.0F / (float)spread;

    for (size_t index = 0; index < count; ++index) {
        const uint8_t value = coverage[index];

        float distance = value >= 128U ? sqrtf(to_uncovered[index])
                                       : -sqrtf(to_covered[index]);

        if (value > 0U && value < 255U) {
            // Coverage tells where the outline crosses this texel far more
            // precisely than the binary distance transform can.
            distance = ((float)value / 255.0F) - 0.5F;
        }

        const float alpha = 128.0F + (distance * unit);

        if (alpha <= 0.0F) {
            field_texels[index] = 0U;
        } else if (alpha >= 255.0F) {
            field_texels[index] = 255U;
        } else {
            field_texels[index] = (uint8_t)lroundf(alpha);
        }
    }

    free(to_covered);
    free(to_uncovered);
    return MANO_OK;
}
