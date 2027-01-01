#include "manotete/game/ui/card_surface.h"

#include <math.h>
#include <stdint.h>

#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/surfaces.h"
#include "manotete/engine/ui/text_engine.h"

static mano_corners_t face_corners(float radius) {
    return mano_uniform_corners(fmaxf(1.0F, radius - MANO_THEME_STROKE));
}

static mano_color_t rgba(uint8_t r, uint8_t g, uint8_t b, float alpha) {
    float clamped = alpha < 0.0F ? 0.0F : (alpha > 1.0F ? 1.0F : alpha);
    mano_color_t value = {r, g, b, (uint8_t)(clamped * 255.0F + 0.5F)};
    return value;
}

mano_card_geometry_t mano_card_geometry_for(mano_rect_t box, float radius) {
    mano_card_geometry_t value;
    value.box = box;
    value.face = mano_rect_inset_uniform(box, MANO_THEME_STROKE);
    value.radius = radius;
    return value;
}

mano_card_geometry_t mano_card_geometry_flush(mano_rect_t box, float radius) {
    mano_card_geometry_t value;
    value.box = box;
    value.face = box;
    value.radius = radius;
    return value;
}

mano_rect_t mano_card_cross_slot(mano_card_geometry_t card) {
    const float margin = 6.0F;
    const float size = 26.0F;
    mano_rect_t value;
    value.x = mano_rect_right(card.face) - margin - size;
    value.y = card.face.y + margin;
    value.w = size;
    value.h = size;
    return value;
}

void mano_card_surface_draw_face(const mano_frame_t *frame,
                                 const mano_card_geometry_t *card,
                                 const mano_card_face_look_t *look) {
    const mano_corners_t outer = mano_uniform_corners(card->radius);
    const mano_corners_t inner = face_corners(card->radius);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(
        draw, card->box, mano_color_scaled_alpha(look->tint, look->opacity),
        outer);

    if (look->image != MANO_TEXTURE_NONE) {
        mano_image_style_t style;
        style.radius = inner;
        style.tint = rgba(255, 255, 255, look->opacity * look->image_dim);
        style.cover = look->fit == MANO_CARD_FIT_COVER;

        if (look->fit == MANO_CARD_FIT_COVER) {
            mano_draw_list_image(draw, look->image, card->face, style,
                                 look->image_aspect);
        } else {
            const mano_rect_t target =
                look->fit == MANO_CARD_FIT_CONTAIN
                    ? mano_contain_rect(mano_rect_inset_uniform(
                                            card->face, MANO_THEME_STROKE),
                                        look->image_aspect)
                    : card->face;

            mano_draw_list_image(draw, look->image, target, style,
                                 look->image_aspect);
        }
    }

    if (look->has_border) {
        mano_draw_list_stroke(
            draw, card->box,
            mano_color_scaled_alpha(look->border, look->opacity), outer,
            MANO_THEME_STROKE);
    }
}

void mano_card_surface_draw_feedback(const mano_frame_t *frame,
                                     const mano_card_geometry_t *card,
                                     const mano_card_feedback_t *feedback) {
    const mano_corners_t inner = face_corners(card->radius);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    if (feedback->hover > 0.0F) {
        mano_draw_list_fill_rounded(
            draw, card->face,
            rgba(255, 255, 255, feedback->hover * 0.16F * feedback->opacity),
            inner);
    }

    if (feedback->press > 0.0F) {
        mano_draw_list_fill_rounded(
            draw, card->face,
            rgba(0, 0, 0, feedback->press * 0.24F * feedback->opacity), inner);
    }

    // Cards have no outline; a selected one lifts in brightness instead.
    if (feedback->selected > 0.0F) {
        mano_draw_list_fill_rounded(
            draw, card->face,
            rgba(255, 255, 255, feedback->selected * 0.10F * feedback->opacity),
            inner);
    }
}

void mano_card_surface_draw_bar(const mano_frame_t *frame,
                                const mano_card_geometry_t *card,
                                const mano_card_bar_look_t *bar) {
    if (bar->name == NULL || bar->name_size == 0) {
        return;
    }

    const mano_corners_t inner = face_corners(card->radius);

    const float line_y =
        mano_rect_bottom(card->face) - bar->height - MANO_THEME_STROKE;

    mano_rect_t box;
    box.x = card->face.x;
    box.y = line_y + MANO_THEME_STROKE;
    box.w = card->face.w;
    box.h = bar->height;

    mano_corners_t radius;
    radius.top_left = 0.0F;
    radius.top_right = 0.0F;
    radius.bottom_right = inner.bottom_right;
    radius.bottom_left = inner.bottom_left;

    mano_surface_painter_t *painter = mano_frame_surfaces(frame);
    mano_draw_list_t *draw = mano_surface_painter_draw(painter);

    mano_draw_list_fill_rounded(
        draw, box, mano_color_scaled_alpha(mano_theme_card_bar, bar->opacity),
        radius);

    mano_surface_painter_divider_h(painter, (mano_point_t){box.x, line_y},
                                   box.w, mano_theme_card_bar_line,
                                   bar->opacity);

    mano_text_style_t style = mano_make_text_style(
        bar->font, mano_color_scaled_alpha(bar->tint, bar->opacity),
        MANO_TEXT_ALIGN_CENTER, bar->height, MANO_FONT_FACE_BODY);

    style.ellipsis = bar->ellipsis;

    if (bar->clip) {
        mano_draw_list_push_clip(draw, box);
    }

    mano_rect_t text_box = box;
    text_box.x += 4.0F;
    text_box.w -= 8.0F;

    mano_surface_painter_draw_text(painter, text_box, bar->name, bar->name_size,
                                   &style);

    if (bar->clip) {
        mano_draw_list_pop_clip(draw);
    }
}

void mano_card_surface_draw_cross(const mano_frame_t *frame,
                                  mano_widget_id_t id,
                                  const mano_widget_state_t *state,
                                  const mano_card_geometry_t *card,
                                  bool enabled, float opacity) {
    const mano_rect_t box = mano_card_cross_slot(*card);
    const bool hot = enabled && mano_frame_hot(frame, box);

    mano_frame_approach(frame, &state->hover,
                        (mano_anim_glide_t){hot ? 1.0F : 0.0F, 8.0F});

    const bool held =
        enabled && mano_pointer_input_buttons(mano_frame_pointer(frame)).down &&
        mano_focus_state_pressed_id(mano_frame_focus(frame)) == id;

    mano_frame_approach(
        frame, &state->press,
        (mano_anim_glide_t){held ? 1.0F : 0.0F, MANO_CARD_PRESS_SPEED});

    const mano_color_t face = mano_widget_with_state(
        mano_theme_danger_press, mano_theme_danger, mano_theme_danger_deep,
        state->hover, state->press);

    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    mano_draw_list_fill_rounded(draw, box,
                                mano_color_scaled_alpha(face, opacity), radius);

    mano_draw_list_stroke(
        draw, box, mano_color_scaled_alpha(mano_theme_danger_deep, opacity),
        radius, MANO_THEME_STROKE);

    mano_surface_painter_label_centered(
        mano_frame_surfaces(frame), box, "\xC3\x97", 2, MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(mano_theme_on_danger, opacity));
}

void mano_card_surface_draw_plus_mark(const mano_frame_t *frame,
                                      const mano_card_geometry_t *card,
                                      float opacity) {
    const mano_text_style_t style = mano_make_text_style(
        56, mano_color_scaled_alpha(mano_theme_secondary, opacity),
        MANO_TEXT_ALIGN_CENTER, card->box.h, MANO_FONT_FACE_BODY);

    mano_surface_painter_draw_text(mano_frame_surfaces(frame), card->box, "+",
                                   1, &style);
}
