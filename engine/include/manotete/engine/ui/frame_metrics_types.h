#ifndef MANO_ENGINE_UI_FRAME_METRICS_TYPES_H
#define MANO_ENGINE_UI_FRAME_METRICS_TYPES_H

/// Window size, scale and frame time a frame lays itself out in, handed to
/// `mano_frame_metrics_reset` as one value so the dp and pixel
/// extents can never trade places.
typedef struct mano_metrics_values {
    float scale;
    float dt;
    int dp_width;
    int dp_height;
    int pixel_width;
    int pixel_height;
} mano_metrics_values_t;

#endif // MANO_ENGINE_UI_FRAME_METRICS_TYPES_H
