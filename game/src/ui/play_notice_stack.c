#include "manotete/game/ui/play_notice_stack.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"

#define MANO_PLAY_NOTICE_FADE_IN_SPEED 4.0F
#define MANO_PLAY_NOTICE_HOLD_SECONDS 3.0F
#define MANO_PLAY_NOTICE_FADE_OUT_SPEED (1.0F / 0.3F)
#define MANO_PLAY_NOTICE_Y_RATE 12.0F
#define MANO_PLAY_NOTICE_GAP 8.0F
#define MANO_PLAY_NOTICE_PADDING_X 12.0F
#define MANO_PLAY_NOTICE_PADDING_Y 8.0F
#define MANO_PLAY_NOTICE_WIDTH_SHARE 0.70F
#define MANO_PLAY_NOTICE_LIMIT 5U

static bool play_notice_live(const mano_play_ui_notice_t *notice) {
    return notice->phase == MANO_PLAY_UI_NOTICE_FADE_IN ||
           notice->phase == MANO_PLAY_UI_NOTICE_HOLD;
}

static mano_text_style_t play_notice_style(float alpha) {
    mano_text_style_t style = {
        .size = (int)MANO_THEME_SMALL_SIZE,
        .tint = mano_color_scaled_alpha(mano_theme_body_text, alpha),
        .align = MANO_TEXT_ALIGN_LEFT,
        .line_height = 0.0F,
        .wrap = true,
        .face = MANO_FONT_FACE_BODY,
        .reveal = 0.0F,
    };

    (void)style.line_height;
    (void)style.reveal;
    return style;
}

static size_t
play_first_notice_kept(const mano_play_notice_measure_list_t *measures,
                       float budget) {
    if (measures->count == 0U) {
        return 0U;
    }

    float taken =
        measures->items[measures->count - 1U].box_height + MANO_PLAY_NOTICE_GAP;

    for (size_t index = measures->count - 1U; index > 0U; --index) {
        taken += measures->items[index - 1U].box_height + MANO_PLAY_NOTICE_GAP;

        if (taken > budget) {
            return index;
        }
    }

    return 0U;
}

void mano_play_notice_stack_advance(mano_play_ui_notice_t *notice, float dt) {
    switch (notice->phase) {
    case MANO_PLAY_UI_NOTICE_FADE_IN:
        notice->alpha =
            mano_anim_approach(notice->alpha,
                               (mano_anim_glide_t){
                                   .target = 1.0F,
                                   .speed = MANO_PLAY_NOTICE_FADE_IN_SPEED,
                               },
                               dt);

        if (notice->alpha >= 1.0F) {
            notice->phase = MANO_PLAY_UI_NOTICE_HOLD;
            notice->hold = 0.0F;
        }

        break;

    case MANO_PLAY_UI_NOTICE_HOLD:
        notice->hold += dt;

        if (notice->hold >= MANO_PLAY_NOTICE_HOLD_SECONDS) {
            notice->phase = MANO_PLAY_UI_NOTICE_FADE_OUT;
        }

        break;

    case MANO_PLAY_UI_NOTICE_FADE_OUT:
        notice->alpha =
            mano_anim_approach(notice->alpha,
                               (mano_anim_glide_t){
                                   .target = 0.0F,
                                   .speed = MANO_PLAY_NOTICE_FADE_OUT_SPEED,
                               },
                               dt);

        if (notice->alpha <= 0.0F) {
            notice->phase = MANO_PLAY_UI_NOTICE_DONE;
        }

        break;

    case MANO_PLAY_UI_NOTICE_DONE:
        break;
    }
}

void mano_play_notice_stack_limit(const mano_play_ui_notice_list_t *notices) {
    size_t live = 0U;

    for (size_t index = 0U; index < notices->count; ++index) {
        if (play_notice_live(&notices->items[index])) {
            ++live;
        }
    }

    for (size_t index = 0U;
         index < notices->count && live > MANO_PLAY_NOTICE_LIMIT; ++index) {
        if (play_notice_live(&notices->items[index])) {
            notices->items[index].phase = MANO_PLAY_UI_NOTICE_FADE_OUT;
            --live;
        }
    }
}

static mano_play_notice_measure_t
play_notice_measure_one(mano_frame_t *frame,
                        const mano_play_ui_notice_t *notice) {
    const mano_text_style_t style = play_notice_style(notice->alpha);
    const char *text = notice->text != NULL ? notice->text : "";

    const mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    const float text_width = mano_text_engine_measure(
        (mano_text_engine_t *)engine, text, strlen(text), &style);

    const float dp_width =
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of(frame));

    const mano_play_notice_measure_t measure = {
        .box_width = fminf(dp_width * MANO_PLAY_NOTICE_WIDTH_SHARE,
                           text_width + (MANO_PLAY_NOTICE_PADDING_X * 2.0F)),
        .inner_width = 0.0F,
        .text_height = 0.0F,
        .box_height = 0.0F,
    };

    mano_play_notice_measure_t result = measure;

    result.inner_width =
        fmaxf(1.0F, result.box_width - (MANO_PLAY_NOTICE_PADDING_X * 2.0F));

    result.text_height = mano_text_engine_measure_height(
        (mano_text_engine_t *)engine, text, strlen(text), &style,
        result.inner_width);

    result.box_height =
        result.text_height + (MANO_PLAY_NOTICE_PADDING_Y * 2.0F);

    return result;
}

mano_play_notice_measure_list_t
mano_play_notice_stack_measure(const mano_frame_t *frame,
                               const mano_play_ui_notice_list_t *notices) {
    mano_play_notice_measure_list_t measures;
    memset(&measures, 0, sizeof(measures));

    if (notices->count == 0U) {
        return measures;
    }

    measures.items = malloc(notices->count * sizeof(*measures.items));

    if (measures.items == NULL) {
        return measures;
    }

    measures.capacity = notices->count;
    measures.count = notices->count;

    for (size_t index = 0U; index < notices->count; ++index) {
        measures.items[index] =
            play_notice_measure_one(frame, &notices->items[index]);
    }

    return measures;
}

void mano_play_notice_stack_trim(
    const mano_play_ui_notice_list_t *notices,
    const mano_play_notice_measure_list_t *measures, float budget) {
    const size_t first = play_first_notice_kept(measures, budget);
    const size_t count = first < notices->count ? first : notices->count;

    for (size_t index = 0U; index < count; ++index) {
        if (play_notice_live(&notices->items[index])) {
            notices->items[index].phase = MANO_PLAY_UI_NOTICE_FADE_OUT;
        }
    }
}

void mano_play_notice_stack_layout(const mano_frame_t *frame,
                                   mano_play_ui_notice_t *notice,
                                   const mano_play_notice_measure_t *measure,
                                   float *next_y) {
    const mano_text_style_t style = play_notice_style(notice->alpha);
    float row_y = *next_y;

    if (notice->has_y) {
        row_y =
            mano_anim_ease(notice->y, (mano_anim_ease_motion_t){
                                          .target = *next_y,
                                          .delta_time = mano_frame_metrics_dt(
                                              mano_frame_metrics_of(frame)),
                                          .rate = MANO_PLAY_NOTICE_Y_RATE,
                                      });
    }

    notice->has_y = true;
    notice->y = row_y;
    *next_y += measure->box_height + MANO_PLAY_NOTICE_GAP;

    const float dp_width =
        (float)mano_frame_metrics_dp_width(mano_frame_metrics_of(frame));

    const mano_rect_t box = {
        (dp_width - measure->box_width) * 0.5F,
        row_y,
        measure->box_width,
        measure->box_height,
    };

    const mano_panel_look_t look = {
        .face =
            mano_color_scaled_alpha(mano_theme_panel, notice->alpha * 0.92F),
        .line = mano_color_scaled_alpha(mano_theme_border, notice->alpha),
        .radius = 12.0F,
    };

    mano_surface_painter_panel_surface(mano_frame_surfaces(frame), box, look,
                                       1.0F);

    const mano_rect_t inner_box = {
        box.x + MANO_PLAY_NOTICE_PADDING_X,
        box.y + MANO_PLAY_NOTICE_PADDING_Y,
        measure->inner_width,
        measure->text_height,
    };

    const char *text = notice->text != NULL ? notice->text : "";

    mano_text_engine_draw(mano_surface_painter_text(mano_frame_surfaces(frame)),
                          mano_surface_painter_draw(mano_frame_surfaces(frame)),
                          text, strlen(text), inner_box, &style);
}

void mano_play_notice_stack_prune(mano_play_ui_notice_list_t *notices) {
    size_t out = 0U;

    for (size_t index = 0U; index < notices->count; ++index) {
        if (notices->items[index].phase != MANO_PLAY_UI_NOTICE_DONE) {
            notices->items[out++] = notices->items[index];
        } else {
            free(notices->items[index].text);
        }
    }

    notices->count = out;
}

void mano_play_ui_notice_list_release(mano_play_ui_notice_list_t *notices) {
    for (size_t index = 0U; index < notices->count; ++index) {
        free(notices->items[index].text);
    }

    free(notices->items);
    memset(notices, 0, sizeof(*notices));
}
