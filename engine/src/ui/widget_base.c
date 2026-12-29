#include "manotete/engine/ui/widget_base.h"

#include <math.h>

#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/keyboard_input.h"
#include "manotete/engine/ui/pointer_input.h"

static const float DRAG_THRESHOLD = 2.0F;
static const float CARET_PERIOD = 1.0F;
static const float CARET_FADE_SPEED = 5.0F;
static const float CARET_TAU = 6.28318530717958647692F;

void mano_widget_approach_hover(mano_frame_t *frame, mano_widget_state_t *state,
                                bool hot) {
    mano_frame_approach(frame, &state->hover,
                        (mano_anim_glide_t){
                            .target = hot ? 1.0F : 0.0F,
                            .speed = MANO_HOVER_SPEED,
                        });
}

float mano_widget_approach_select(mano_frame_t *frame,
                                  mano_widget_state_t *state, bool selected,
                                  float speed) {
    mano_frame_approach(frame, &state->select,
                        (mano_anim_glide_t){
                            .target = selected ? 1.0F : 0.0F,
                            .speed = speed,
                        });

    return state->select;
}

bool mano_widget_pressable(mano_frame_t *frame, mano_widget_id_t id,
                           mano_rect_t box, mano_widget_state_t *state,
                           bool enabled) {
    if (!state->enabled_known) {
        state->enabled = enabled ? 1.0F : 0.0F;
        state->enabled_known = true;
    }

    mano_frame_approach(frame, &state->enabled,
                        (mano_anim_glide_t){
                            .target = enabled ? 1.0F : 0.0F,
                            .speed = MANO_ENABLE_SPEED,
                        });

    const bool hot = mano_frame_hot(frame, box) && enabled;

    mano_widget_approach_hover(frame, state, hot);

    mano_focus_state_t *focus = mano_frame_focus(frame);
    const mano_pointer_input_t *pointer = mano_frame_pointer_const(frame);
    const mano_mouse_flags_t buttons = mano_pointer_input_buttons(pointer);
    const mano_widget_id_t pressed_id = mano_focus_state_pressed_id(focus);

    if (hot && buttons.pressed && pressed_id == 0U) {
        mano_focus_state_set_pressed_id(focus, id);
    }

    const bool held = buttons.down && mano_focus_state_pressed_id(focus) == id;

    mano_frame_approach(frame, &state->press,
                        (mano_anim_glide_t){
                            .target = held && enabled ? 1.0F : 0.0F,
                            .speed = MANO_PRESS_SPEED,
                        });

    if (buttons.released && mano_focus_state_pressed_id(focus) == id) {
        // Only the control under the release may finish the click: a control in
        // a layer below can share the id, and stealing the release there would
        // leave the popup button dead while the hidden one pulses instead.
        if (!mano_rect_contains_point(box, mano_pointer_input_mouse(pointer))) {
            return false;
        }

        mano_focus_state_set_pressed_id(focus, 0U);

        return hot;
    }

    return false;
}

void mano_widget_begin_pointer_edit(mano_frame_t *frame, mano_widget_id_t id,
                                    mano_widget_state_t *state) {
    state->press_position =
        mano_pointer_input_mouse(mano_frame_pointer_const(frame));

    state->dragging = false;

    mano_focus_state_t *focus = mano_frame_focus(frame);

    mano_focus_state_set_pressed_id(focus, id);
    mano_focus_state_set_focus_id(focus, id);
    mano_focus_state_set_focus_clicked(focus, true);
}

void mano_widget_release_pointer_edit(mano_frame_t *frame, mano_widget_id_t id,
                                      mano_widget_state_t *state) {
    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer_const(frame));

    mano_focus_state_t *focus = mano_frame_focus(frame);

    if (buttons.released && mano_focus_state_pressed_id(focus) == id) {
        mano_focus_state_set_pressed_id(focus, 0U);
        state->dragging = false;
    }
}

void mano_widget_update_drag_latch(mano_frame_t *frame, mano_widget_id_t id,
                                   mano_widget_state_t *state, bool active) {
    const mano_pointer_input_t *pointer = mano_frame_pointer_const(frame);
    const mano_point_t mouse = mano_pointer_input_mouse(pointer);

    if (!active ||
        mano_focus_state_pressed_id(mano_frame_focus_const(frame)) != id ||
        !mano_pointer_input_buttons(pointer).down || state->dragging) {
        return;
    }

    if (fabsf(mouse.x - state->press_position.x) > DRAG_THRESHOLD ||
        fabsf(mouse.y - state->press_position.y) > DRAG_THRESHOLD) {
        state->dragging = true;
    }
}

float mano_widget_caret_opacity(mano_frame_t *frame, mano_widget_state_t *state,
                                bool focused, bool selecting, bool restart) {
    if (!focused) {
        state->caret_focused = false;
        state->caret_phase = 0.0F;

        mano_frame_approach(frame, &state->caret_opacity,
                            (mano_anim_glide_t){
                                .target = 0.0F,
                                .speed = CARET_FADE_SPEED,
                            });

        return state->caret_opacity;
    }

    if (!state->caret_focused) {
        state->caret_phase = 0.0F;
    }

    state->caret_focused = true;

    if (selecting || restart) {
        state->caret_phase = 0.0F;
        state->caret_opacity = 1.0F;
        return 1.0F;
    }

    state->caret_phase =
        fmodf(state->caret_phase +
                  mano_frame_metrics_dt(mano_frame_metrics_of(frame)),
              CARET_PERIOD);

    const float target = 0.5F + (0.5F * cosf(CARET_TAU * state->caret_phase));

    state->caret_opacity = target;

    return state->caret_opacity;
}

mano_caret_paint_t mano_widget_caret_paint_of(mano_frame_t *frame,
                                              mano_widget_state_t *state,
                                              bool focused, bool clicked,
                                              bool typed) {
    const bool selecting = focused && state->caret != state->anchor;

    const char *composition =
        mano_keyboard_input_composition(mano_frame_keys_const(frame), NULL);

    const float blink =
        mano_widget_caret_opacity(frame, state, focused || clicked, selecting,
                                  clicked || typed || composition[0] != '\0' ||
                                      mano_widget_caret_restart(frame));

    return (mano_caret_paint_t){
        .selecting = selecting,
        .blink = blink,
    };
}

bool mano_widget_pointer_held(const mano_frame_t *frame) {
    const mano_pointer_input_t *pointer = mano_frame_pointer_const(frame);

    return mano_pointer_input_buttons(pointer).down ||
           mano_pointer_input_touch(pointer).finger_down;
}

bool mano_widget_finger_taken(const mano_frame_t *frame, mano_widget_id_t id) {
    const mano_widget_id_t capture =
        mano_focus_state_touch_capture(mano_frame_focus_const(frame));

    return capture != 0U && capture != id;
}

bool mano_widget_caret_restart(const mano_frame_t *frame) {
    return mano_keyboard_input_caret_restart(mano_frame_keys_const(frame));
}
