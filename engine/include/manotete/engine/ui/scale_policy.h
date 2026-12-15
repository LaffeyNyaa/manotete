#ifndef MANOTETE_ENGINE_UI_SCALE_POLICY_H
#define MANOTETE_ENGINE_UI_SCALE_POLICY_H

#include "manotete/engine/ui/types.h"

namespace manotete::engine::ui {
inline constexpr float ui_reference_width = 1280.0F;
inline constexpr float ui_reference_height = 720.0F;
inline constexpr float ui_scale_min = 0.6F;

/** The phone's smallest side is far below the reference, so a plain fit would
    render this interface as if it were projected on a wall; the boost trades
    the area it costs for text a player can read at arm's length, and the
    ceiling rises with it so a tall portrait window is not capped short. */
inline constexpr float ui_scale_boost = 1.15F;

inline constexpr float ui_scale_max = 3.5F;

/** The gap the interface keeps from every edge of a window the system covers
    somewhere, so a control is never flush against a phone's bezel, rounded
    corner or notch. */
inline constexpr float ui_safe_margin_dp = 20.0F;

/** Returns the UI scale a window of the given pixel size should use: how much
    larger the UI is than it would be on the 1280x720 reference. */
float target_ui_scale(int pixel_width, int pixel_height);

/** The pixels the interface keeps clear at each edge of the window. */
struct viewport_inset {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

/** Combines the system-protected rectangle of a window with
    `ui_safe_margin_dp`, taking the larger of the two per edge: a notch or a
    navigation bar wins over the margin where it is deeper, and the margin still
    applies to the edges no system UI intrudes on. `safe_area` lies in window
    pixels. A window the system covers nowhere is left whole, because a desktop
    edge is a visible frame the screens were composed against, and so is a
    rectangle that is empty or reaches outside the window, which describes
    nothing this window can be inset by. One axis never loses more than a
    quarter of its extent. */
viewport_inset target_viewport_inset(const rect &safe_area, int pixel_width,
                                     int pixel_height, float scale);
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_SCALE_POLICY_H
