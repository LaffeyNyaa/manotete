#include "manotete/game/ui/lobby_panel.h"

#include <algorithm>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
rect lobby_center_area(const frame &frame) {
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
        .w = panel.w - (inset * 2.0F),
        .h = panel.h - (inset * 2.0F),
    };
}

rect lobby_panel_box(const frame &frame,
                     const lobby_panel_helpers::panel_measure &measure) {
    const rect center = lobby_center_area(frame);
    const float inset = measure.padding + engine::ui::theme::stroke;

    const float width =
        std::min(lobby_panel_width, center.w - (modal_margin * 2.0F));

    const float natural = measure.content_height + (inset * 2.0F);

    const float height = std::min(natural, center.h - (modal_margin * 2.0F));

    return {
        .x = center.x + ((center.w - width) * 0.5F),
        .y = center.y + ((center.h - height) * 0.5F),
        .w = width,
        .h = height,
    };
}

void lobby_panel_helpers::draw_lobby_panel(frame &frame, const rect &panel,
                                           float opacity) {
    const float alpha = std::clamp(opacity, 0.0F, 1.0F);

    frame.surfaces().panel_surface(
        panel,
        {
            .face = engine::ui::theme::dialog.with_alpha(0xF5),
            .line = engine::ui::theme::border_strong,
        },
        alpha);
}
} // namespace manotete::game::ui
