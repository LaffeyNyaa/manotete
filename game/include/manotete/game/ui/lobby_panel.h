#pragma once

#include <algorithm>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {

/** Width the centered panel of the join and loading screens takes, shared so
    both present the same measure. */
inline constexpr float lobby_panel_width = 640.0f;

/** The area the centered panel sits in, below the page header. */
inline rect lobby_center_area(const frame_state &frame) {
    const rect body = page_area(frame);

    return {body.x, body.y + header_height, body.w, body.h - header_height};
}

/** The area inside a lobby panel border and its padding. */
inline rect lobby_panel_content(const rect &panel, float padding) {
    const float inset = padding + engine::ui::theme::stroke;

    return {panel.x + inset, panel.y + inset, panel.w - inset * 2.0f,
            panel.h - inset * 2.0f};
}

/** Centers a lobby panel whose content takes `content_height` and whose padding
    is `padding` in the page. */
inline rect lobby_panel_box(const frame_state &frame, float content_height,
                            float padding) {
    const rect center = lobby_center_area(frame);
    const float inset = padding + engine::ui::theme::stroke;
    const float height = content_height + inset * 2.0f;

    return {center.x + (center.w - lobby_panel_width) * 0.5f,
            center.y + (center.h - height) * 0.5f, lobby_panel_width, height};
}

/** Draws a lobby panel, faded by `opacity`. */
inline void draw_lobby_panel(frame_state &frame, const rect &panel,
                             float opacity) {
    const engine::ui::corners radius{engine::ui::theme::panel_radius};
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    frame.draw->fill_rounded(
        panel, engine::ui::rgb(0x17171E, 0xF5).scaled_alpha(alpha), radius);

    frame.draw->stroke(panel,
                       engine::ui::theme::border_strong.scaled_alpha(alpha),
                       radius, engine::ui::theme::stroke);
}

} // namespace manotete::game::ui
