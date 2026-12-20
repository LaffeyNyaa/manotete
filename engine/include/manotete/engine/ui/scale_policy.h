#ifndef MANOTETE_ENGINE_UI_SCALE_POLICY_H
#define MANOTETE_ENGINE_UI_SCALE_POLICY_H

namespace manotete::engine::ui {
inline constexpr float ui_reference_width = 1280.0F;
inline constexpr float ui_reference_height = 720.0F;
inline constexpr float ui_scale_min = 0.6F;

/// The phone's smallest side is far below the reference, so a plain fit would
/// render this interface as if it were projected on a wall; the boost trades
/// the area it costs for text a player can read at arm's length, and the
/// ceiling rises with it so a tall portrait window is not capped short.
inline constexpr float ui_scale_boost = 1.15F;

inline constexpr float ui_scale_max = 3.5F;

/// Returns the UI scale a window of the given pixel size should use: how much
/// larger the UI is than it would be on the 1280x720 reference.
float target_ui_scale(int pixel_width, int pixel_height);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_SCALE_POLICY_H
