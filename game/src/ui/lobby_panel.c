#include "manotete/game/ui/lobby_panel.h"

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_types.h"

mano_rect_t mano_lobby_center_area(const mano_frame_t *frame) {
    const mano_rect_t body = mano_screen_page_area(frame);

    return (mano_rect_t){
        .x = body.x,
        .y = body.y + MANO_SCREEN_HEADER_HEIGHT,
        .w = body.w,
        .h = body.h - MANO_SCREEN_HEADER_HEIGHT,
    };
}

mano_rect_t mano_lobby_panel_content(mano_rect_t panel, float padding) {
    const float inset = padding + MANO_THEME_STROKE;

    return (mano_rect_t){
        .x = panel.x + inset,
        .y = panel.y + inset,
        .w = panel.w - (inset * 2.0F),
        .h = panel.h - (inset * 2.0F),
    };
}

mano_rect_t mano_lobby_panel_box(const mano_frame_t *frame,
                                 mano_lobby_panel_measure_t measure) {
    const mano_rect_t center = mano_lobby_center_area(frame);
    const float inset = measure.padding + MANO_THEME_STROKE;

    const float width =
        MANO_LOBBY_PANEL_WIDTH < center.w - (MANO_MODAL_MARGIN * 2.0F)
            ? MANO_LOBBY_PANEL_WIDTH
            : center.w - (MANO_MODAL_MARGIN * 2.0F);

    const float natural = measure.content_height + (inset * 2.0F);

    const float height = natural < center.h - (MANO_MODAL_MARGIN * 2.0F)
                             ? natural
                             : center.h - (MANO_MODAL_MARGIN * 2.0F);

    return (mano_rect_t){
        .x = center.x + ((center.w - width) * 0.5F),
        .y = center.y + ((center.h - height) * 0.5F),
        .w = width > 0.0F ? width : 0.0F,
        .h = height > 0.0F ? height : 0.0F,
    };
}

void mano_lobby_panel_draw(const mano_frame_t *frame, mano_rect_t panel,
                           float opacity) {
    float alpha = opacity;

    if (alpha < 0.0F) {
        alpha = 0.0F;
    } else if (alpha > 1.0F) {
        alpha = 1.0F;
    }

    const mano_panel_look_t look = {
        .face = mano_color_with_alpha(mano_theme_dialog, 0xF5),
        .line = mano_theme_border_strong,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), panel, look,
                                       alpha);
}
