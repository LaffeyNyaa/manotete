#include "manotete/engine/ui/progress_draw.h"

#include <math.h>
#include <stdio.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

// Font size of the percentage caption drawn inside every progress bar.
static const int LABEL_FONT_SIZE = 14;

static float clamp_unit(float value) {
    if (value < 0.0F) {
        return 0.0F;
    }

    if (value > 1.0F) {
        return 1.0F;
    }

    return value;
}

mano_progress_bar_style_t mano_progress_bar_style_default(void) {
    mano_progress_bar_style_t style = {0};

    style.radius = mano_uniform_corners(0.0F);
    style.fill_floor = 0.0F;
    style.opacity = 1.0F;
    style.round_percent = true;

    return style;
}

void mano_progress_bar_paint(mano_draw_list_t *draw, mano_text_engine_t *text,
                             mano_rect_t box, float fraction,
                             const mano_progress_bar_style_t *style) {
    if (draw == NULL || text == NULL || style == NULL) {
        return;
    }

    const float amount = clamp_unit(fraction);
    const float opacity = clamp_unit(style->opacity);

    mano_draw_list_fill_rounded(draw, box,
                                mano_color_scaled_alpha(style->track, opacity),
                                style->radius);

    mano_draw_list_stroke(draw, box,
                          mano_color_scaled_alpha(style->border, opacity),
                          style->radius, MANO_THEME_STROKE);

    if (amount > 0.0F) {
        const float filled = box.w * amount;

        const float width =
            filled > style->fill_floor ? filled : style->fill_floor;

        mano_draw_list_fill_rounded(
            draw,
            (mano_rect_t){
                .x = box.x,
                .y = box.y,
                .w = width,
                .h = box.h,
            },
            mano_color_scaled_alpha(style->fill, opacity), style->radius);
    }

    // The caption is borrowed when the caller already formatted it, and built
    // here from the fraction otherwise.
    char derived[8];
    const char *caption = style->percent_text;
    size_t caption_size = style->percent_text_size;

    if (caption == NULL || caption_size == 0) {
        const float scaled = amount * 100.0F;

        const int whole =
            style->round_percent ? (int)lroundf(scaled) : (int)scaled;

        const int written = snprintf(derived, sizeof(derived), "%d%%", whole);

        if (written < 0 || (size_t)written >= sizeof(derived)) {
            derived[0] = '\0';
            caption_size = 0;
        } else {
            caption_size = (size_t)written;
        }

        caption = derived;
    }

    mano_text_style_t label = mano_make_text_style(
        LABEL_FONT_SIZE, mano_color_scaled_alpha(style->text, opacity),
        MANO_TEXT_ALIGN_CENTER, 0.0F, MANO_FONT_FACE_BODY);

    label.line_height = box.h - (style->label_inset * 2.0F);

    mano_text_engine_draw(text, draw, caption, caption_size,
                          mano_rect_inset_uniform(box, style->label_inset),
                          &label);
}
