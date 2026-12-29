#include "manotete/engine/ui/frame_metrics.h"

#include <stdlib.h>

struct mano_frame_metrics {
    float scale;
    float dt;
    int dp_width;
    int dp_height;
    int pixel_width;
    int pixel_height;
    mano_rect_t viewport;
};

mano_frame_metrics_t *mano_frame_metrics_create(void) {
    return calloc(1U, sizeof(mano_frame_metrics_t));
}

void mano_frame_metrics_destroy(mano_frame_metrics_t *metrics) {
    free(metrics);
}

void mano_frame_metrics_reset(mano_frame_metrics_t *metrics,
                              mano_metrics_values_t values) {
    if (metrics == NULL) {
        return;
    }

    metrics->scale = values.scale;
    metrics->dt = values.dt;
    metrics->dp_width = values.dp_width;
    metrics->dp_height = values.dp_height;
    metrics->pixel_width = values.pixel_width;
    metrics->pixel_height = values.pixel_height;

    const mano_rect_t viewport = {0.0F, 0.0F, (float)values.dp_width,
                                  (float)values.dp_height};

    metrics->viewport = viewport;
}

float mano_frame_metrics_scale(const mano_frame_metrics_t *metrics) {
    return metrics != NULL ? metrics->scale : 1.0F;
}

float mano_frame_metrics_dt(const mano_frame_metrics_t *metrics) {
    return metrics != NULL ? metrics->dt : 0.0F;
}

int mano_frame_metrics_dp_width(const mano_frame_metrics_t *metrics) {
    return metrics != NULL ? metrics->dp_width : 0;
}

int mano_frame_metrics_dp_height(const mano_frame_metrics_t *metrics) {
    return metrics != NULL ? metrics->dp_height : 0;
}

int mano_frame_metrics_pixel_width(const mano_frame_metrics_t *metrics) {
    return metrics != NULL ? metrics->pixel_width : 0;
}

int mano_frame_metrics_pixel_height(const mano_frame_metrics_t *metrics) {
    return metrics != NULL ? metrics->pixel_height : 0;
}

mano_rect_t mano_frame_metrics_viewport(const mano_frame_metrics_t *metrics) {
    if (metrics == NULL) {
        const mano_rect_t empty = {0.0F, 0.0F, 0.0F, 0.0F};
        return empty;
    }

    return metrics->viewport;
}
