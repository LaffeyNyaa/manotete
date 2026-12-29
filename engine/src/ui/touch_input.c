#include "manotete/engine/ui/touch_input.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/gesture_tracker.h"

struct mano_touch_state {
    mano_finger_set_t fingers;
    mano_point_t pan_delta;
    float zoom_scale;
    mano_point_t zoom_anchor;
    float pinch_distance;
    bool panning;
    bool pinching;
    bool long_press_fired;
    bool suppress_click;
    bool tap_pending;
    bool released;
};

mano_touch_state_t *mano_touch_state_create(void) {
    mano_touch_state_t *state = calloc(1U, sizeof(mano_touch_state_t));

    if (state != NULL) {
        state->zoom_scale = 1.0F;
    }

    return state;
}

void mano_touch_state_destroy(mano_touch_state_t *state) { free(state); }

void mano_touch_state_begin_frame(mano_touch_state_t *state, uint64_t now_ms,
                                  mano_touch_gesture_t *output) {
    if (state == NULL || output == NULL) {
        return;
    }

    memset(output, 0, sizeof(*output));

    output->pan_delta = state->pan_delta;
    output->zoom_scale = state->zoom_scale;
    output->zoom_anchor = state->zoom_anchor;
    output->panning = state->panning;
    output->pinching = state->pinching;
    output->suppress_click = state->suppress_click;
    output->tap_pending = state->tap_pending;
    output->finger_down = state->fingers.count > 0U;
    output->finger_released = state->released;

    state->released = false;

    const mano_point_t no_pan = {0.0F, 0.0F};

    state->pan_delta = no_pan;
    state->zoom_scale = 1.0F;

    // An unmoving single finger becomes a long press once it outlives the
    // threshold, and that press suppresses the synthetic click.
    if (state->fingers.count == 1U && !state->panning && !state->pinching &&
        !state->long_press_fired &&
        now_ms - state->fingers.items[0].started_ms >=
            (uint64_t)MANO_LONG_PRESS_MS) {
        state->long_press_fired = true;
        state->suppress_click = true;

        output->long_pressed = true;
        output->long_press_position = state->fingers.items[0].position;
        output->suppress_click = true;
    }
}

void mano_touch_state_down(mano_touch_state_t *state, uint64_t id,
                           mano_point_t position, uint64_t now_ms) {
    if (state == NULL || state->fingers.count >= MANO_MAXIMUM_FINGERS ||
        mano_gesture_find_finger(&state->fingers, id) < state->fingers.count) {
        return;
    }

    // A fresh sequence starts from nothing, so a stale tap or press flag from
    // the last gesture cannot survive into this one.
    if (state->fingers.count == 0U) {
        const mano_point_t no_pan = {0.0F, 0.0F};

        state->pan_delta = no_pan;
        state->zoom_scale = 1.0F;
        state->pinch_distance = 0.0F;
        state->panning = false;
        state->pinching = false;
        state->long_press_fired = false;
        state->suppress_click = false;
        state->tap_pending = false;
    }

    mano_finger_t *active = &state->fingers.items[state->fingers.count];

    ++state->fingers.count;

    active->id = id;
    active->position = position;
    active->start = position;
    active->started_ms = now_ms;

    if (state->fingers.count >= 2U) {
        state->panning = false;

        const mano_pinch_t pinch =
            mano_gesture_pinch(&state->fingers, state->pinch_distance);

        state->zoom_anchor = pinch.anchor;
        state->zoom_scale *= pinch.scale;
        state->pinch_distance = pinch.separation;
        state->pinching = true;
        state->suppress_click = true;
        state->long_press_fired = true;
    }
}

void mano_touch_state_move(mano_touch_state_t *state, uint64_t id,
                           mano_point_t position) {
    if (state == NULL) {
        return;
    }

    const size_t index = mano_gesture_find_finger(&state->fingers, id);

    if (index >= state->fingers.count) {
        return;
    }

    mano_finger_t *active = &state->fingers.items[index];
    const mano_point_t previous = active->position;

    active->position = position;

    if (state->fingers.count >= 2U) {
        const mano_pinch_t pinch =
            mano_gesture_pinch(&state->fingers, state->pinch_distance);

        state->zoom_anchor = pinch.anchor;
        state->zoom_scale *= pinch.scale;
        state->pinch_distance = pinch.separation;
        state->pinching = true;
        state->suppress_click = true;
        state->long_press_fired = true;

        return;
    }

    if (mano_gesture_distance(position, active->start) >
        MANO_TOUCH_DRAG_THRESHOLD) {
        state->panning = true;
        state->suppress_click = true;
        // A drag outlives the long-press threshold without becoming one, so a
        // long-press drag can keep following the pointer.
        state->long_press_fired = true;
    }

    if (state->panning) {
        state->pan_delta.x += position.x - previous.x;
        state->pan_delta.y += position.y - previous.y;
    }
}

void mano_touch_state_up(mano_touch_state_t *state, uint64_t id) {
    if (state == NULL) {
        return;
    }

    const size_t index = mano_gesture_find_finger(&state->fingers, id);

    if (index >= state->fingers.count) {
        return;
    }

    const bool was_single = state->fingers.count == 1U;

    mano_gesture_remove_finger(&state->fingers, index);

    if (was_single) {
        state->tap_pending = !state->suppress_click;
        state->panning = false;
        state->pinching = false;
        state->released = true;

        return;
    }

    state->suppress_click = true;
    state->tap_pending = false;

    const mano_pinch_t pinch =
        mano_gesture_pinch(&state->fingers, state->pinch_distance);

    state->zoom_anchor = pinch.anchor;
    state->zoom_scale *= pinch.scale;
    state->pinch_distance = pinch.separation;
    state->pinching = state->fingers.count >= 2U;
}

void mano_touch_state_cancel(mano_touch_state_t *state) {
    if (state == NULL) {
        return;
    }

    memset(&state->fingers, 0, sizeof(state->fingers));

    const mano_point_t no_pan = {0.0F, 0.0F};

    state->pan_delta = no_pan;
    state->zoom_scale = 1.0F;
    state->pinch_distance = 0.0F;
    state->panning = false;
    state->pinching = false;
    state->long_press_fired = false;
    state->tap_pending = false;
    state->suppress_click = true;
    state->released = true;
}

size_t mano_touch_state_count(const mano_touch_state_t *state) {
    return state != NULL ? state->fingers.count : 0U;
}

mano_finger_t mano_touch_state_finger_at(const mano_touch_state_t *state,
                                         size_t index) {
    if (state == NULL || index >= state->fingers.count) {
        const mano_finger_t empty = {0U, {0.0F, 0.0F}, {0.0F, 0.0F}, 0U};
        return empty;
    }

    return state->fingers.items[index];
}

bool mano_touch_state_panning(const mano_touch_state_t *state) {
    return state != NULL && state->panning;
}

bool mano_touch_state_pinching(const mano_touch_state_t *state) {
    return state != NULL && state->pinching;
}
