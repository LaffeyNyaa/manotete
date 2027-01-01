#include "manotete/game/ui/dialogue.h"

#include <math.h>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/scroll_metrics.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/ui/text_shadow.h"

void mano_typewriter_reset(mano_typewriter_t *typer, size_t codepoints) {
    typer->shown = 0.0F;
    typer->length = codepoints;
}

void mano_typewriter_advance(mano_typewriter_t *typer, float delta) {
    const float end = (float)typer->length;

    if (typer->shown < end) {
        const float next = typer->shown + (MANO_DIALOGUE_TYPING_SPEED * delta);
        typer->shown = next < end ? next : end;
    }
}

void mano_typewriter_finish(mano_typewriter_t *typer) {
    typer->shown = (float)typer->length;
}

bool mano_typewriter_complete(const mano_typewriter_t *typer) {
    return typer->shown >= (float)typer->length;
}

mano_rect_t mano_play_dialogue_box(const mano_frame_t *frame) {
    const int width =
        mano_frame_metrics_dp_width(mano_frame_metrics_of_const(frame));

    const int height =
        mano_frame_metrics_dp_height(mano_frame_metrics_of_const(frame));

    return (mano_rect_t){
        .x = MANO_PLAY_DIALOGUE_SIDE,
        .y = (float)height - MANO_PLAY_DIALOGUE_BOTTOM -
             MANO_PLAY_DIALOGUE_HEIGHT,
        .w = (float)width - (MANO_PLAY_DIALOGUE_SIDE * 2.0F),
        .h = MANO_PLAY_DIALOGUE_HEIGHT,
    };
}

static float
mano_dialogue_draw_speaker(const mano_frame_t *frame, mano_rect_t content,
                           const char *speaker, size_t speaker_size,
                           const mano_dialogue_style_t *style, float opacity) {
    mano_text_style_t name_style = mano_make_text_style(
        style->name_size, mano_color_scaled_alpha(style->speaker_tint, opacity),
        MANO_TEXT_ALIGN_LEFT, style->name_line_height, MANO_FONT_FACE_TITLE);

    name_style.ellipsis = true;

    float name_height = 0.0F;

    if (speaker != NULL && speaker_size > 0) {
        mano_text_engine_t *engine =
            mano_surface_painter_text(mano_frame_surfaces(frame));

        name_height = mano_text_engine_measure_height(
            engine, speaker, speaker_size, &name_style, content.w);

        const mano_rect_t name_box = {
            .x = content.x,
            .y = content.y,
            .w = content.w,
            .h = name_height,
        };

        if (style->text_shadow) {
            mano_draw_text_shadow(frame, speaker, speaker_size, name_box,
                                  &name_style,
                                  opacity * MANO_DIALOGUE_SHADOW_ALPHA_SHARE);
        }

        mano_surface_painter_draw_text(mano_frame_surfaces(frame), name_box,
                                       speaker, speaker_size, &name_style);

        name_height += style->name_gap;
    }

    return name_height > style->name_height ? name_height : style->name_height;
}

static void mano_dialogue_draw_text_body(const mano_frame_t *frame,
                                         mano_rect_t content, float body_bottom,
                                         const char *text, size_t text_size,
                                         const mano_typewriter_t *typer,
                                         const mano_dialogue_style_t *style,
                                         mano_widget_id_t scroll_id,
                                         mano_text_body_layout_t layout) {
    const float opacity = layout.opacity;
    const float text_top = content.y + layout.name_height;

    const float gutter =
        style->scroll_gutter > 0.0F ? style->scroll_gutter : MANO_SCROLL_GUTTER;

    mano_text_style_t body_style = mano_make_text_style(
        style->text_size,
        mano_color_scaled_alpha(mano_theme_body_text, opacity),
        MANO_TEXT_ALIGN_LEFT, style->text_line_height, MANO_FONT_FACE_BODY);

    body_style.wrap = true;

    if (typer != NULL) {
        body_style.reveal = typer->shown;
    }

    const mano_rect_t body = {
        .x = content.x,
        .y = text_top,
        .w = content.w,
        .h = body_bottom - text_top > 1.0F ? body_bottom - text_top : 1.0F,
    };

    mano_text_engine_t *engine =
        mano_surface_painter_text(mano_frame_surfaces(frame));

    float text_width = content.w > 1.0F ? content.w : 1.0F;

    float text_height = mano_text_engine_measure_height(
        engine, text, text_size, &body_style, text_width);

    if (mano_scrolls(body, text_height)) {
        text_width = content.w - gutter > 1.0F ? content.w - gutter : 1.0F;

        text_height = mano_text_engine_measure_height(engine, text, text_size,
                                                      &body_style, text_width);
    }

    const float offset = mano_scroll_widget_area(mano_frame_scrolling(frame),
                                                 scroll_id, body, text_height);

    if (text != NULL && text_size > 0) {
        const mano_rect_t text_box = {
            .x = body.x,
            .y = body.y - offset,
            .w = text_width,
            .h = text_height,
        };

        if (style->text_shadow) {
            mano_draw_text_shadow(frame, text, text_size, text_box, &body_style,
                                  opacity * MANO_DIALOGUE_SHADOW_ALPHA_SHARE);
        }

        mano_surface_painter_draw_text(mano_frame_surfaces(frame), text_box,
                                       text, text_size, &body_style);
    }

    mano_scroll_widget_area_end(mano_frame_scrolling(frame), scroll_id, body,
                                (mano_scroll_view_t){
                                    .content_height = text_height,
                                    .offset = offset,
                                },
                                opacity);
}

mano_rect_t mano_dialogue_panel(const mano_frame_t *frame, mano_rect_t box,
                                const mano_dialogue_style_t *style) {
    const float opacity = style->opacity < 0.0F
                              ? 0.0F
                              : (style->opacity > 1.0F ? 1.0F : style->opacity);

    if (style->panel && opacity > 0.0F) {
        const float stroke = MANO_THEME_STROKE;

        const float inner_radius =
            style->radius > stroke ? style->radius - stroke : 0.0F;

        mano_draw_list_t *draw =
            mano_surface_painter_draw(mano_frame_surfaces(frame));

        mano_draw_list_fill_rounded(
            draw, mano_rect_inset_uniform(box, stroke),
            mano_color_scaled_alpha(style->fill, opacity),
            mano_uniform_corners(inner_radius));

        mano_draw_list_stroke(draw, box,
                              mano_color_scaled_alpha(style->border, opacity),
                              mano_uniform_corners(style->radius), stroke);
    }

    return (mano_rect_t){
        .x = box.x + style->padding_x + MANO_THEME_STROKE,
        .y = box.y + style->padding_top + MANO_THEME_STROKE,
        .w = box.w - ((style->padding_x + MANO_THEME_STROKE) * 2.0F),
        .h = box.h - style->padding_top - style->padding_bottom -
             (MANO_THEME_STROKE * 2.0F),
    };
}

void mano_dialogue_body(const mano_frame_t *frame, mano_rect_t content,
                        float body_bottom, mano_dialogue_lines_t lines,
                        const mano_typewriter_t *typer,
                        const mano_dialogue_style_t *style,
                        mano_widget_id_t scroll_id) {
    const float opacity = style->opacity < 0.0F
                              ? 0.0F
                              : (style->opacity > 1.0F ? 1.0F : style->opacity);

    if (opacity <= 0.0F) {
        return;
    }

    const float name_height = mano_dialogue_draw_speaker(
        frame, content, lines.speaker, lines.speaker_size, style, opacity);

    mano_dialogue_draw_text_body(
        frame, content, body_bottom, lines.text, lines.text_size, typer, style,
        scroll_id,
        (mano_text_body_layout_t){
            .opacity = opacity,
            .name_height = name_height > style->name_height
                               ? name_height
                               : style->name_height,
        });
}
