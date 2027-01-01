#include "manotete/game/ui/dropdown_helpers.h"

#include <string.h>

#include "manotete/engine/ui/deferred_layers.h"
#include "manotete/engine/ui/dropdown_widget.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/pointer_input.h"
#include "manotete/game/ui/panel_block.h"

static void mano_dropdown_clear_pressed(void *userdata) {
    mano_frame_t *frame = userdata;
    mano_focus_state_set_pressed_id(mano_frame_focus(frame), 0);
}

void mano_dropdown_clamp_selected(mano_dropdown_state_t *state, size_t count) {
    if (!state->has_selected || state->selected >= count) {
        state->selected = 0;
        state->has_selected = count > 0;
    }
}

void mano_dropdown_state_sync(mano_dropdown_state_t *state, bool open,
                              int selected, size_t count) {
    if (count == 0U) {
        state->open = false;
        state->selected = 0U;
        state->has_selected = false;
        return;
    }

    state->open = open;
    state->has_selected = true;
    state->selected =
        selected >= 0 && (size_t)selected < count ? (size_t)selected : 0U;
}

int mano_dropdown_state_index(const mano_dropdown_state_t *state) {
    return state != NULL && state->has_selected ? (int)state->selected : -1;
}

void mano_dropdown_field_value(const mano_frame_t *frame, mano_widget_id_t id,
                               mano_rect_t value_box, const char *shown,
                               size_t shown_size,
                               const mano_dropdown_state_t *state, bool enabled,
                               float opacity) {
    mano_dropdown_widget_button(mano_frame_dropdowns(frame), id, value_box,
                                shown, shown_size, &state->open, enabled,
                                opacity);
}

int mano_dropdown_animate(const mano_frame_t *frame, mano_widget_id_t id,
                          mano_rect_t value_box, const char *const *options,
                          size_t count, mano_dropdown_state_t *state,
                          mano_dropdown_before_panel_fn before_panel,
                          const void *user, float opacity) {
    if (count == 0 || options == NULL) {
        return -1;
    }

    mano_dropdown_clamp_selected(state, count);

    const mano_mouse_flags_t buttons =
        mano_pointer_input_buttons(mano_frame_pointer(frame));

    const mano_point_t mouse =
        mano_pointer_input_mouse(mano_frame_pointer(frame));

    if (state->open && buttons.pressed &&
        !mano_rect_contains_point(value_box, mouse)) {
        const mano_rect_t panel = mano_dropdown_widget_panel_box(
            mano_frame_dropdowns(frame), value_box, count,
            mano_frame_state(frame, id)->reveal);

        if (!mano_rect_contains_point(panel, mouse)) {
            state->open = false;

            mano_deferred_layers_queue_popup(
                mano_frame_deferred(frame), mano_dropdown_clear_pressed, frame);
        }
    }

    const bool appear = mano_frame_state(frame, id)->reveal <= 0.0F;
    const float reveal = mano_form_dropdown_reveal(frame, id, state->open);
    int picked = -1;

    if (state->open && reveal >= 1.0F) {
        const int hit = mano_dropdown_widget_panel_pick(
            mano_frame_dropdowns(frame), id, value_box, count);

        if (hit >= 0) {
            picked = hit;
            state->selected = (size_t)hit;
            state->has_selected = true;
            state->open = false;
        }
    }

    if (reveal > 0.0F && (before_panel == NULL || before_panel(user))) {
        mano_form_queue_option_popup(frame, id, value_box, options, count,
                                     reveal, opacity, state->selected, appear);
    }

    return picked;
}

void mano_dropdown_field_draw(const mano_frame_t *frame,
                              const mano_dropdown_field_spec_t *spec) {
    if (frame == NULL || spec == NULL || spec->state == NULL) {
        return;
    }

    mano_dropdown_state_t *state = spec->state;

    const bool panel_shown =
        state->open || mano_frame_state(frame, spec->id)->reveal > 0.0F;

    if (spec->count == 0 && !panel_shown && spec->look.shown == NULL) {
        return;
    }

    if (spec->count > 0) {
        mano_dropdown_clamp_selected(state, spec->count);
    } else {
        state->selected = 0;
        state->has_selected = false;
    }

    const char *label = NULL;

    if (spec->look.shown != NULL) {
        label = spec->look.shown((int)state->selected, spec->look.shown_user);
    } else if (spec->count > 0 && spec->options != NULL) {
        label = spec->options[state->selected];
    } else {
        return;
    }

    mano_dropdown_field_value(frame, spec->id, spec->value_box, label,
                              label != NULL ? strlen(label) : 0U, state,
                              spec->look.enabled, spec->look.opacity);

    if (spec->covered != NULL) {
        mano_panel_block_cover(spec->covered, state->open, spec->value_box,
                               spec->count);
    }

    const int picked =
        mano_dropdown_animate(frame, spec->id, spec->value_box, spec->options,
                              spec->count, state, spec->look.before_panel,
                              spec->look.before_panel_user, spec->look.opacity);

    if (picked >= 0 && spec->on_pick != NULL) {
        spec->on_pick(picked, spec->pick_user);
    }

    if (spec->panel_area != NULL &&
        (state->open || mano_frame_state(frame, spec->id)->reveal > 0.0F)) {
        *spec->panel_area = mano_dropdown_widget_panel_box(
            mano_frame_dropdowns(frame), spec->value_box, spec->count,
            mano_frame_state(frame, spec->id)->reveal);
    }
}

void mano_dropdown_field(const mano_frame_t *frame, mano_widget_id_t id,
                         mano_rect_t value_box, const char *const *options,
                         size_t count, mano_dropdown_state_t *state,
                         mano_dropdown_pick_fn on_pick, void *pick_user,
                         mano_panel_block_t *covered,
                         mano_dropdown_look_t look) {
    const mano_dropdown_field_spec_t spec = {
        .id = id,
        .value_box = value_box,
        .options = options,
        .count = count,
        .state = state,
        .on_pick = on_pick,
        .pick_user = pick_user,
        .covered = covered,
        .look = look,
    };

    mano_dropdown_field_draw(frame, &spec);
}
