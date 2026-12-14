#include "manotete/engine/ui/scale_policy.h"

#include <algorithm>
#include <cmath>

namespace manotete::engine::ui {
float target_ui_scale(int pixel_width, int pixel_height) {
    if (pixel_width <= 0 || pixel_height <= 0) {
        return 1.0f;
    }

    const float scale =
        std::min(static_cast<float>(pixel_width) / ui_reference_width,
                 static_cast<float>(pixel_height) / ui_reference_height);

    return std::clamp(scale * ui_scale_boost, ui_scale_min, ui_scale_max);
}

viewport_inset target_viewport_inset(const rect &safe_area, int pixel_width,
                                     int pixel_height, float scale) {
    viewport_inset result;

    if (pixel_width <= 0 || pixel_height <= 0 || !(scale > 0.0f)) {
        return result;
    }

    const auto width = static_cast<float>(pixel_width);
    const auto height = static_cast<float>(pixel_height);

    // A rectangle that cannot be trusted says nothing about this window, so the
    // layout keeps the whole surface rather than inventing a protected edge.
    if (safe_area.w <= 0.0f || safe_area.h <= 0.0f || safe_area.x < 0.0f ||
        safe_area.y < 0.0f || safe_area.right() > width ||
        safe_area.bottom() > height) {
        return result;
    }

    const int left = static_cast<int>(std::lround(safe_area.x));
    const int top = static_cast<int>(std::lround(safe_area.y));
    const int right = static_cast<int>(std::lround(width - safe_area.right()));

    const int bottom =
        static_cast<int>(std::lround(height - safe_area.bottom()));

    // Where the system covers nothing, no margin is added of its own: a desktop
    // window's edge is a frame the player sees, and every screen was composed
    // against it. A device that protects one edge protects its corners too, so
    // one reported edge lifts all four.
    if (left <= 0 && top <= 0 && right <= 0 && bottom <= 0) {
        return result;
    }

    const int margin = static_cast<int>(std::lround(ui_safe_margin_dp * scale));

    // A system bar deeper than the surface leaves nothing to lay out, so one
    // axis loses at most a quarter of its extent at each of its edges.
    const int horizontal = pixel_width / 4;
    const int vertical = pixel_height / 4;

    return viewport_inset{
        .left = std::min(std::max(left, margin), horizontal),
        .top = std::min(std::max(top, margin), vertical),
        .right = std::min(std::max(margin, right), horizontal),
        .bottom = std::min(std::max(bottom, margin), vertical),
    };
}
} // namespace manotete::engine::ui
