#include "manotete/game/ui/map_edit_layout.h"

#include <algorithm>

#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::game::ui {
rect floor_overlay_box(const rect &canvas_inner) {
    return {
        .x = canvas_inner.x + floor_left,
        .y = canvas_inner.y + floor_top,
        .w = std::min(
            floor_width,
            std::max(canvas_inner.w - (floor_left + floor_right_gap), 0.0F)),
        .h = engine::ui::row_height,
    };
}

rect coordinates_overlay_box(const rect &canvas_inner) {
    const float width = std::min(
        coordinates_width, std::max(canvas_inner.w - coordinates_right, 0.0F));

    return {
        .x = canvas_inner.right() - coordinates_right - width,
        .y = canvas_inner.y + coordinates_top,
        .w = width,
        .h = coordinates_height,
    };
}
} // namespace manotete::game::ui
