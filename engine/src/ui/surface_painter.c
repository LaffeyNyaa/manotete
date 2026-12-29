#include "manotete/engine/ui/surface_painter.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/progress_draw.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"

struct mano_surface_painter {
    mano_draw_list_t *draw;
    mano_text_engine_t *text;
    const mano_frame_metrics_t *metrics;
};

static float clamp_unit(float value) {
    if (value < 0.0F) {
        return 0.0F;
    }

    if (value > 1.0F) {
        return 1.0F;
    }

    return value;
}

static float approach_value(float value, float target, float step) {
    if (value == target) {
        return value;
    }

    return value < target ? fminf(target, value + step)
                          : fmaxf(target, value - step);
}

mano_surface_painter_t *
mano_surface_painter_create(mano_draw_list_t *target,
                            mano_text_engine_t *engine,
                            const mano_frame_metrics_t *metrics) {
    mano_surface_painter_t *painter = malloc(sizeof(mano_surface_painter_t));

    if (painter == NULL) {
        return NULL;
    }

    painter->draw = target;
    painter->text = engine;
    painter->metrics = metrics;
    return painter;
}

void mano_surface_painter_destroy(mano_surface_painter_t *painter) {
    free(painter);
}

void mano_surface_painter_panel_surface(mano_surface_painter_t *painter,
                                        mano_rect_t box, mano_panel_look_t look,
                                        float opacity) {
    const mano_corners_t radius = mano_uniform_corners(look.radius);

    mano_draw_list_fill_rounded(painter->draw, box,
                                mano_color_scaled_alpha(look.face, opacity),
                                radius);

    mano_draw_list_stroke(painter->draw, box,
                          mano_color_scaled_alpha(look.line, opacity), radius,
                          MANO_THEME_STROKE);
}

void mano_surface_painter_divider_h(mano_surface_painter_t *painter,
                                    mano_point_t at, float length,
                                    mano_color_t line, float opacity) {
    mano_draw_list_fill(painter->draw,
                        (mano_rect_t){
                            .x = at.x,
                            .y = at.y,
                            .w = length,
                            .h = MANO_THEME_STROKE,
                        },
                        mano_color_scaled_alpha(line, opacity));
}

void mano_surface_painter_draw_text(mano_surface_painter_t *painter,
                                    mano_rect_t box, const char *text,
                                    size_t size,
                                    const mano_text_style_t *style) {
    if (painter->text == NULL || style == NULL) {
        return;
    }

    mano_text_engine_draw(painter->text, painter->draw, text, size, box, style);
}

void mano_surface_painter_label_centered(mano_surface_painter_t *painter,
                                         mano_rect_t box, const char *label,
                                         size_t label_size, int size,
                                         mano_color_t tint) {
    mano_text_style_t style = mano_make_text_style(
        size, tint, MANO_TEXT_ALIGN_CENTER, 0.0F, MANO_FONT_FACE_BODY);

    style.line_height = box.h;
    mano_surface_painter_draw_text(painter, box, label, label_size, &style);
}

void mano_surface_painter_progress_bar(mano_surface_painter_t *painter,
                                       mano_rect_t box, float fraction) {
    mano_progress_bar_style_t style = mano_progress_bar_style_default();

    style.radius = mano_uniform_corners(box.h * 0.5F);
    style.track = mano_theme_selected;
    style.border = mano_theme_border;
    style.fill = mano_theme_blue;
    style.text = mano_theme_body_text;
    style.label_inset = MANO_THEME_STROKE;
    style.fill_floor = style.radius.top_left;

    mano_progress_bar_paint(painter->draw, painter->text, box, fraction,
                            &style);
}

void mano_surface_painter_modal_backdrop(mano_surface_painter_t *painter,
                                         float opacity) {
    mano_draw_list_fill(
        painter->draw, mano_surface_painter_viewport(painter),
        mano_color_scaled_alpha(mano_theme_dim, clamp_unit(opacity)));
}

void mano_surface_painter_draw_scrollbar(mano_surface_painter_t *painter,
                                         mano_widget_state_t *state,
                                         mano_scroll_metrics_t metrics,
                                         mano_scrollbar_view_t view, bool hot,
                                         bool dragging) {
    const float step =
        mano_frame_metrics_dt(painter->metrics) * MANO_HOVER_SPEED;

    state->bar_hover =
        approach_value(state->bar_hover, hot ? 1.0F : 0.0F, step);

    state->bar_drag =
        approach_value(state->bar_drag, dragging ? 1.0F : 0.0F, step);

    mano_surface_painter_paint_scrollbar(painter, metrics, view,
                                         state->bar_hover, state->bar_drag);
}

void mano_surface_painter_paint_scrollbar(mano_surface_painter_t *painter,
                                          mano_scroll_metrics_t metrics,
                                          mano_scrollbar_view_t view,
                                          float hover, float drag) {
    mano_scrollbar_painter_paint_scrollbar(painter->draw, metrics,
                                           (mano_scrollbar_paint_t){
                                               .offset = view.offset,
                                               .alpha = view.alpha,
                                               .hover = hover,
                                               .drag = drag,
                                           });
}

void mano_surface_painter_draw_caret(mano_surface_painter_t *painter,
                                     mano_rect_t caret_box, float blink,
                                     float alpha) {
    if (blink <= 0.0F) {
        return;
    }

    const long level = lroundf(blink * 255.0F * alpha);

    const uint8_t channel =
        (uint8_t)(level < 0 ? 0 : (level > 255 ? 255 : level));

    mano_draw_list_fill(painter->draw, caret_box,
                        mano_color_with_alpha(mano_theme_body_text, channel));
}

mano_draw_list_t *mano_surface_painter_draw(mano_surface_painter_t *painter) {
    return painter->draw;
}

mano_text_engine_t *mano_surface_painter_text(mano_surface_painter_t *painter) {
    return painter->text;
}

const mano_text_engine_t *
mano_surface_painter_text_const(const mano_surface_painter_t *painter) {
    return painter->text;
}

mano_rect_t
mano_surface_painter_viewport(const mano_surface_painter_t *painter) {
    return mano_frame_metrics_viewport(painter->metrics);
}
