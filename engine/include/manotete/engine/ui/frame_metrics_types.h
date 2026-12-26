#ifndef MANOTETE_ENGINE_UI_FRAME_METRICS_TYPES_H
#define MANOTETE_ENGINE_UI_FRAME_METRICS_TYPES_H

namespace manotete::engine::ui {
/// Window size, scale and frame time a frame lays itself out in.
struct metrics_values {
    float scale = 1.0F;
    float dt = 0.0F;
    int dp_width = 0;
    int dp_height = 0;
    int pixel_width = 0;
    int pixel_height = 0;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_FRAME_METRICS_TYPES_H
