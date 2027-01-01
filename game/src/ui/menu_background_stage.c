#include "manotete/game/ui/menu_background_stage.h"

#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/surface_painter.h"

void mano_menu_background_draw_stage_mask(const mano_frame_t *frame,
                                          float alpha) {
    if (alpha <= 0.0F) {
        return;
    }

    if (alpha > 1.0F) {
        alpha = 1.0F;
    }

    const mano_color_t tint = {
        .r = 0U,
        .g = 0U,
        .b = 0U,
        .a = (uint8_t)(alpha * 255.0F),
    };

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)), tint);
}
