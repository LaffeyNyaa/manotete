#ifndef MANOTETE_ENGINE_UI_SCALE_POLICY_H
#define MANOTETE_ENGINE_UI_SCALE_POLICY_H

namespace manotete::engine::ui {
inline constexpr float ui_reference_width = 1280.0f;
inline constexpr float ui_reference_height = 720.0f;
inline constexpr float ui_scale_min = 0.6f;
inline constexpr float ui_scale_max = 3.0f;

/** Returns the UI scale a window of the given pixel size should use: how much
    larger the UI is than it would be on the 1280x720 reference. */
float target_ui_scale(int pixel_width, int pixel_height);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_SCALE_POLICY_H
