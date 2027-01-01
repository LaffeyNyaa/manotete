#include "manotete/game/ui/text_shadow.h"

#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"

void mano_draw_text_shadow(const mano_frame_t *frame, const char *text,
                           size_t text_size, mano_rect_t box,
                           const mano_text_style_t *style, float alpha) {
    if (style == NULL) {
        return;
    }

    mano_text_style_t shadow = *style;
    shadow.tint = mano_color_scaled_alpha(mano_theme_backdrop, alpha);

    const mano_rect_t offset = {
        .x = box.x + MANO_TEXT_SHADOW_OFFSET,
        .y = box.y + MANO_TEXT_SHADOW_OFFSET,
        .w = box.w,
        .h = box.h,
    };

    mano_surface_painter_t *surfaces = mano_frame_surfaces(frame);

    mano_text_engine_draw(mano_surface_painter_text(surfaces),
                          mano_surface_painter_draw(surfaces), text, text_size,
                          offset, &shadow);
}
