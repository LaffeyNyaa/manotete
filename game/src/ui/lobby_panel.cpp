#include "manotete/game/ui/lobby_panel.h"

#include <algorithm>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
rect lobby_center_area(const frame_state &frame) {
    const rect body = page_area(frame);

    return {
        .x = body.x,
        .y = body.y + header_height,
        .w = body.w,
        .h = body.h - header_height,
    };
}

rect lobby_panel_content(const rect &panel, float padding) {
    const float inset = padding + engine::ui::theme::stroke;

    return {
        .x = panel.x + inset,
        .y = panel.y + inset,
        .w = panel.w - (inset * 2.0f),
        .h = panel.h - (inset * 2.0f),
    };
}

rect lobby_panel_box(const frame_state &frame, const panel_measure &measure) {
    const rect center = lobby_center_area(frame);
    const float inset = measure.padding + engine::ui::theme::stroke;
    const float height = measure.content_height + (inset * 2.0f);

    return {
        .x = center.x + ((center.w - lobby_panel_width) * 0.5f),
        .y = center.y + ((center.h - height) * 0.5f),
        .w = lobby_panel_width,
        .h = height,
    };
}

void draw_lobby_panel(frame_state &frame, const rect &panel, float opacity) {
    const engine::ui::corners radius =
        engine::ui::uniform_corners(engine::ui::theme::panel_radius);

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    frame.draw->fill_rounded(
        panel, engine::ui::rgb(0x17171E, 0xF5).scaled_alpha(alpha), radius);

    frame.draw->stroke(panel,
                       engine::ui::theme::border_strong.scaled_alpha(alpha),
                       radius, engine::ui::theme::stroke);
}
} // namespace manotete::game::ui
