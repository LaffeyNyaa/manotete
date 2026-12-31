#include "manotete/engine/ui/button_widget.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/scalar.h"
#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_base.h"
#include "manotete/engine/ui/widget_common.h"

struct mano_button_widget {
    mano_frame_t *frame;
    mano_surface_painter_t *painter;
};

// Track and thumb sizes the slider geometry derives from, so the painted parts
// and the drag span can never disagree.
static const float SLIDER_TRACK_HEIGHT = 4.0F;

static const float SLIDER_THUMB_SIZE = 18.0F;

// U+221A SQUARE ROOT is the check mark the checkbox paints.
static const char CHECK_MARK[] = "\xE2\x88\x9A";

typedef struct slider_geometry {
    mano_rect_t track;
    float thumb_x;
    float thumb_y;
    float thumb_size;
    float thumb_radius;
    float track_height;
} slider_geometry;

static mano_state_shares_t shares_of(const mano_widget_state_t *state) {
    const mano_state_shares_t shares = {
        .hover = state->hover,
        .select = 0.0F,
        .press = state->press,
    };

    return shares;
}

static mano_color_t neutral_face(const mano_widget_state_t *state) {
    const mano_face_steps_t steps = {
        .rest = mano_theme_control,
        .hover = mano_theme_control_hover,
        .lit = mano_theme_control,
        .press = mano_theme_control_press,
    };

    return mano_widget_face_color(steps, shares_of(state));
}

static mano_color_t neutral_line(const mano_widget_state_t *state) {
    const mano_face_steps_t steps = {
        .rest = mano_theme_border,
        .hover = mano_theme_border_hover,
        .lit = mano_theme_border,
        .press = mano_theme_border_press,
    };

    return mano_widget_face_color(steps, shares_of(state));
}

static mano_color_t primary_face(const mano_widget_state_t *state) {
    const mano_face_steps_t steps = {
        .rest = mano_theme_primary,
        .hover = mano_theme_primary_hover,
        .lit = mano_theme_primary,
        .press = mano_theme_primary_press,
    };

    return mano_widget_face_color(steps, shares_of(state));
}

static mano_color_t primary_line(const mano_widget_state_t *state) {
    const mano_face_steps_t steps = {
        .rest = mano_theme_border_strong,
        .hover = mano_theme_border_primary_hover,
        .lit = mano_theme_border_strong,
        .press = mano_theme_border_strong,
    };

    return mano_widget_face_color(steps, shares_of(state));
}

static mano_color_t danger_face(const mano_widget_state_t *state) {
    const mano_face_steps_t steps = {
        .rest = mano_theme_danger,
        .hover = mano_theme_danger_hover,
        .lit = mano_theme_danger,
        .press = mano_theme_danger_press,
    };

    return mano_widget_face_color(steps, shares_of(state));
}

static slider_geometry measure_slider(mano_rect_t box,
                                      mano_slider_range_t range, float value) {
    slider_geometry geometry = {0};

    geometry.track_height = SLIDER_TRACK_HEIGHT;
    geometry.thumb_size = SLIDER_THUMB_SIZE;
    geometry.thumb_radius = SLIDER_THUMB_SIZE * 0.5F;

    geometry.track.x = box.x + (SLIDER_THUMB_SIZE * 0.5F);
    geometry.track.y = box.y + ((box.h - SLIDER_TRACK_HEIGHT) * 0.5F);
    geometry.track.w = box.w - SLIDER_THUMB_SIZE;
    geometry.track.h = SLIDER_TRACK_HEIGHT;

    if (geometry.track.w < 0.0F) {
        geometry.track.w = 0.0F;
    }

    const float span = range.maximum - range.minimum;

    const float fraction =
        span > 0.0F ? mano_scalar_clamp_unit((value - range.minimum) / span)
                    : 0.0F;

    geometry.thumb_x = geometry.track.x + (fraction * geometry.track.w);
    geometry.thumb_y = box.y + ((box.h - SLIDER_THUMB_SIZE) * 0.5F);

    return geometry;
}

static bool drive_slider(mano_button_widget_t *widget, mano_widget_id_t id,
                         mano_widget_state_t *state,
                         const slider_geometry *geometry, bool hot,
                         mano_slider_range_t range, float *value) {
    mano_frame_t *frame = widget->frame;
    mano_focus_state_t *focus = mano_frame_focus(frame);
    mano_pointer_input_t *pointer = mano_frame_pointer(frame);

    mano_frame_approach(frame, &state->hover,
                        (mano_anim_glide_t){
                            .target = hot ? 1.0F : 0.0F,
                            .speed = MANO_HOVER_SPEED,
                        });

    const mano_mouse_flags_t buttons = mano_pointer_input_buttons(pointer);

    if (hot && buttons.pressed && mano_focus_state_pressed_id(focus) == 0) {
        mano_focus_state_set_pressed_id(focus, id);
        state->dragging = true;
    }

    const bool finger_down = mano_pointer_input_touch(pointer).finger_down;

    if (state->dragging && !(buttons.down || finger_down)) {
        state->dragging = false;
    }

    mano_frame_approach(frame, &state->press,
                        (mano_anim_glide_t){
                            .target = state->dragging ? 1.0F : 0.0F,
                            .speed = MANO_PRESS_SPEED,
                        });

    bool changed = false;

    // The knob grabs the finger for the whole drag, so a page underneath never
    // scrolls with the same one.
    if (state->dragging) {
        mano_focus_state_set_touch_capture(focus, id);
    }

    const float span = range.maximum - range.minimum;

    if (state->dragging && geometry->track.w > 0.0F) {
        const float position = mano_scalar_clamp_unit(
            (mano_pointer_input_mouse(pointer).x - geometry->track.x) /
            geometry->track.w);

        const float candidate = range.minimum + (position * span);

        if (candidate != *value) {
            *value = candidate;
            changed = true;
        }
    }

    if (buttons.released && mano_focus_state_pressed_id(focus) == id) {
        mano_focus_state_set_pressed_id(focus, 0);
    }

    return changed;
}

static void paint_slider(mano_button_widget_t *widget,
                         const mano_widget_state_t *state,
                         const slider_geometry *geometry) {
    mano_draw_list_t *draw = mano_surface_painter_draw(widget->painter);

    const mano_color_t track_color = mano_widget_with_state(
        mano_theme_control_hover, mano_theme_border_strong,
        mano_theme_control_press, state->hover, state->press);

    const mano_color_t filled = mano_widget_with_state(
        mano_theme_blue, mano_theme_blue_hover, mano_theme_blue_press,
        state->hover, state->press);

    const mano_corners_t track_radius =
        mano_uniform_corners(geometry->track_height * 0.5F);

    mano_draw_list_fill_rounded(draw, geometry->track, track_color,
                                track_radius);

    mano_rect_t fill_box = {
        .x = geometry->track.x,
        .y = geometry->track.y,
        .w = geometry->thumb_x - geometry->track.x - 1.0F,
        .h = geometry->track_height,
    };

    if (fill_box.w < 0.0F) {
        fill_box.w = 0.0F;
    }

    mano_draw_list_fill_rounded(draw, fill_box, filled, track_radius);

    const mano_rect_t thumb = {
        .x = geometry->thumb_x - geometry->thumb_radius,
        .y = geometry->thumb_y,
        .w = geometry->thumb_size,
        .h = geometry->thumb_size,
    };

    const mano_color_t thumb_color = mano_widget_with_state(
        mano_color_rgb(0xF0F2F7U, 0xFFU), mano_color_rgb(0xFFFFFFU, 0xFFU),
        mano_color_rgb(0xC9CEDAU, 0xFFU), state->hover, state->press);

    mano_draw_list_fill_rounded(
        draw, thumb, thumb_color,
        mano_uniform_corners(geometry->thumb_size * 0.5F));
}

mano_button_widget_t *
mano_button_widget_create(mano_frame_t *frame,
                          mano_surface_painter_t *painter) {
    if (frame == NULL || painter == NULL) {
        return NULL;
    }

    mano_button_widget_t *widget = malloc(sizeof(*widget));

    if (widget == NULL) {
        return NULL;
    }

    widget->frame = frame;
    widget->painter = painter;

    return widget;
}

void mano_button_widget_destroy(mano_button_widget_t *widget) { free(widget); }

bool mano_button_widget_button(mano_button_widget_t *widget,
                               mano_widget_id_t id, mano_rect_t box,
                               const char *label, size_t label_size,
                               const mano_button_style_t *style) {
    const mano_button_style_t NEUTRAL = {
        .primary = false,
        .danger = false,
        .disabled = false,
        .font_size = MANO_THEME_BODY_SIZE,
        .align = MANO_TEXT_ALIGN_CENTER,
        .alpha = 1.0F,
        .face_alpha = 1.0F,
    };

    const mano_button_style_t *look = style != NULL ? style : &NEUTRAL;

    mano_widget_state_t *state = mano_frame_state(widget->frame, id);

    const bool activated =
        mano_widget_pressable(widget->frame, id, box, state, !look->disabled);

    mano_color_t face = neutral_face(state);
    mano_color_t line = neutral_line(state);

    mano_color_t text = mano_color_mix(
        mano_theme_body_text, mano_theme_body_text_hover, state->hover);

    if (look->primary) {
        face = primary_face(state);
        line = primary_line(state);
        text = mano_theme_on_primary;
    } else if (look->danger) {
        face = danger_face(state);
        line = face;
        text = mano_theme_on_danger;
    }

    const float on = mano_scalar_clamp_unit(state->enabled);

    face = mano_color_mix(mano_theme_control_disabled, face, on);

    line = mano_color_mix(mano_theme_border_disabled, line, on);

    text = mano_color_mix(mano_theme_disabled_text, text, on);

    const float alpha = mano_scalar_clamp_unit(look->alpha);
    const float face_alpha = mano_scalar_clamp_unit(look->face_alpha);

    const int font_size =
        look->font_size > 0 ? look->font_size : MANO_THEME_BODY_SIZE;

    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    mano_draw_list_t *draw = mano_surface_painter_draw(widget->painter);

    // `face_alpha` applies after the opaque state blend, so the face keeps a
    // constant share across rest, hover and press while still multiplying with
    // the whole-control `alpha`.
    const mano_color_t face_tint = mano_color_scaled_alpha(
        mano_color_scaled_alpha(face, alpha), face_alpha);

    const mano_color_t line_tint = mano_color_scaled_alpha(line, alpha);

    const mano_color_t text_tint = mano_color_scaled_alpha(text, alpha);

    mano_draw_list_fill_rounded(draw, box, face_tint, radius);

    mano_draw_list_stroke(draw, box, line_tint, radius, MANO_THEME_STROKE);

    if (label != NULL && label_size > 0) {
        const mano_rect_t inner =
            mano_rect_inset(box, (mano_edge_insets_t){
                                     .left = MANO_THEME_STROKE,
                                     .top = 0.0F,
                                     .right = MANO_THEME_STROKE,
                                     .bottom = 0.0F,
                                 });

        mano_surface_painter_label_centered(widget->painter, inner, label,
                                            label_size, font_size, text_tint);
    }

    return activated;
}

bool mano_button_widget_checkbox(mano_button_widget_t *widget,
                                 mano_widget_id_t id, mano_rect_t box,
                                 bool checked, bool enabled, float opacity) {
    return mano_button_widget_checkbox_in(widget, id, box, box, checked,
                                          enabled, opacity);
}

bool mano_button_widget_checkbox_in(mano_button_widget_t *widget,
                                    mano_widget_id_t id, mano_rect_t box,
                                    mano_rect_t hit_box, bool checked,
                                    bool enabled, float opacity) {
    mano_widget_state_t *state = mano_frame_state(widget->frame, id);

    if (mano_widget_pressable(widget->frame, id, hit_box, state, enabled)) {
        checked = !checked;
    }

    const mano_corners_t radius =
        mano_uniform_corners(MANO_THEME_CONTROL_RADIUS);

    const float blend = mano_widget_approach_select(widget->frame, state,
                                                    checked, MANO_HOVER_SPEED);

    const mano_color_t face =
        mano_color_mix(neutral_face(state), primary_face(state), blend);

    const mano_color_t idle_line = mano_color_mix(
        mano_theme_border, mano_theme_border_hover, state->hover);

    const mano_color_t line =
        mano_color_mix(idle_line, primary_line(state), blend);

    const float on = mano_scalar_clamp_unit(state->enabled);
    const float alpha = mano_scalar_clamp_unit(opacity);

    const mano_color_t face_tint =
        mano_color_mix(mano_theme_control_disabled, face, on);

    const mano_color_t line_tint =
        mano_color_mix(mano_theme_border_disabled, line, on);

    mano_draw_list_t *draw = mano_surface_painter_draw(widget->painter);

    mano_draw_list_fill_rounded(
        draw, box, mano_color_scaled_alpha(face_tint, alpha), radius);

    mano_draw_list_stroke(draw, box, mano_color_scaled_alpha(line_tint, alpha),
                          radius, MANO_THEME_STROKE);

    if (blend > 0.01F) {
        const mano_color_t mark =
            mano_color_mix(mano_theme_disabled_text, mano_theme_body_text, on);

        mano_surface_painter_label_centered(
            widget->painter, box, CHECK_MARK, sizeof(CHECK_MARK) - 1,
            (int)(box.h * 0.66F), mano_color_scaled_alpha(mark, alpha * blend));
    }

    return checked;
}

bool mano_button_widget_slider(mano_button_widget_t *widget,
                               mano_widget_id_t id, mano_rect_t box,
                               float *value, mano_slider_range_t range) {
    if (value == NULL) {
        return false;
    }

    mano_widget_state_t *state = mano_frame_state(widget->frame, id);

    const slider_geometry geometry = measure_slider(box, range, *value);

    const bool hot = mano_frame_hot(widget->frame, box);

    const bool changed =
        drive_slider(widget, id, state, &geometry, hot, range, value);

    paint_slider(widget, state, &geometry);

    return changed;
}
