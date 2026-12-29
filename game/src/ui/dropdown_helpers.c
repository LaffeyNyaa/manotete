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

void mano_dropdown_field_value(mano_frame_t *frame, mano_widget_id_t id,
                               mano_rect_t value_box, const char *shown,
                               size_t shown_size, mano_dropdown_state_t *state,
                               bool enabled, float opacity) {
    mano_dropdown_widget_button(mano_frame_dropdowns(frame), id, value_box,
                                shown, shown_size, &state->open, enabled,
                                opacity);
}

int mano_dropdown_animate(mano_frame_t *frame, mano_widget_id_t id,
                          mano_rect_t value_box, const char *const *options,
                          size_t count, mano_dropdown_state_t *state,
                          mano_dropdown_before_panel_fn before_panel,
                          void *user, float opacity) {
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

void mano_dropdown_field(mano_frame_t *frame, mano_widget_id_t id,
                         mano_rect_t value_box, const char *const *options,
                         size_t count, mano_dropdown_state_t *state,
                         mano_dropdown_pick_fn on_pick, void *pick_user,
                         mano_panel_block_t *covered,
                         mano_dropdown_look_t look) {
    const bool panel_shown =
        state->open || mano_frame_state(frame, id)->reveal > 0.0F;

    if (count == 0 && !panel_shown && look.shown == NULL) {
        return;
    }

    if (count > 0) {
        mano_dropdown_clamp_selected(state, count);
    } else {
        state->selected = 0;
        state->has_selected = false;
    }

    const char *label = NULL;

    if (look.shown != NULL) {
        label = look.shown((int)state->selected, look.shown_user);
    } else if (count > 0 && options != NULL) {
        label = options[state->selected];
    } else {
        return;
    }

    mano_dropdown_field_value(frame, id, value_box, label,
                              label != NULL ? strlen(label) : 0U, state,
                              look.enabled, look.opacity);

    if (covered != NULL) {
        mano_panel_block_cover(covered, state->open, value_box, count);
    }

    const int picked = mano_dropdown_animate(
        frame, id, value_box, options, count, state, look.before_panel,
        look.before_panel_user, look.opacity);

    if (picked >= 0 && on_pick != NULL) {
        on_pick(picked, pick_user);
    }
}
