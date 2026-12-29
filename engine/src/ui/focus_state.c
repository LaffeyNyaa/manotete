#include "manotete/engine/ui/focus_state.h"

#include <stdlib.h>
#include <string.h>

struct mano_focus_state {
    mano_focus_flags_t flags;
    mano_focus_ids_t ids;
    mano_text_focus_t text;
};

mano_focus_state_t *mano_focus_state_create(void) {
    mano_focus_state_t *state = calloc(1U, sizeof(mano_focus_state_t));

    if (state != NULL) {
        state->flags.interactive = true;
    }

    return state;
}

void mano_focus_state_destroy(mano_focus_state_t *state) { free(state); }

void mano_focus_state_set(mano_focus_state_t *state,
                          mano_focus_flags_t values) {
    if (state != NULL) {
        state->flags = values;
    }
}

void mano_focus_state_set_interactive(mano_focus_state_t *state, bool value) {
    if (state != NULL) {
        state->flags.interactive = value;
    }
}

void mano_focus_state_set_blocked(mano_focus_state_t *state, bool value) {
    if (state != NULL) {
        state->flags.blocked = value;
    }
}

void mano_focus_state_set_pressed_id(mano_focus_state_t *state,
                                     mano_widget_id_t value) {
    if (state != NULL) {
        state->ids.pressed = value;
    }
}

void mano_focus_state_set_focus_id(mano_focus_state_t *state,
                                   mano_widget_id_t value) {
    if (state != NULL) {
        state->ids.focused = value;
    }
}

void mano_focus_state_set_focus_clicked(mano_focus_state_t *state, bool value) {
    if (state != NULL) {
        state->flags.focus_clicked = value;
    }
}

void mano_focus_state_set_touch_capture(mano_focus_state_t *state,
                                        mano_widget_id_t value) {
    if (state != NULL) {
        state->ids.touch_capture = value;
    }
}

void mano_focus_state_set_text_focus(mano_focus_state_t *state,
                                     mano_text_focus_t value) {
    if (state != NULL) {
        state->text = value;
    }
}

void mano_focus_state_clear_text_focus(mano_focus_state_t *state) {
    if (state != NULL) {
        memset(&state->text, 0, sizeof(state->text));
    }
}

void mano_focus_state_sweep_end(mano_focus_state_t *state, bool released,
                                bool pressed) {
    if (state == NULL) {
        return;
    }

    if (released) {
        state->ids.pressed = 0U;
    }

    if (pressed && !state->flags.focus_clicked) {
        state->ids.focused = 0U;
    }
}

mano_focus_flags_t mano_focus_state_flags(const mano_focus_state_t *state) {
    if (state == NULL) {
        const mano_focus_flags_t empty = {false, false, false};
        return empty;
    }

    return state->flags;
}

mano_focus_ids_t mano_focus_state_ids(const mano_focus_state_t *state) {
    if (state == NULL) {
        const mano_focus_ids_t empty = {0U, 0U, 0U};
        return empty;
    }

    return state->ids;
}

mano_text_focus_t
mano_focus_state_focused_text(const mano_focus_state_t *state) {
    if (state == NULL) {
        const mano_text_focus_t empty = {
            0U, {0.0F, 0.0F, 0.0F, 0.0F}, 0.0F, {0.0F, 0.0F, 0.0F, 0.0F}};

        return empty;
    }

    return state->text;
}

bool mano_focus_state_interactive(const mano_focus_state_t *state) {
    return state != NULL && state->flags.interactive;
}

bool mano_focus_state_blocked(const mano_focus_state_t *state) {
    return state != NULL && state->flags.blocked;
}

bool mano_focus_state_focus_clicked(const mano_focus_state_t *state) {
    return state != NULL && state->flags.focus_clicked;
}

mano_widget_id_t mano_focus_state_pressed_id(const mano_focus_state_t *state) {
    return state != NULL ? state->ids.pressed : 0U;
}

mano_widget_id_t mano_focus_state_focus_id(const mano_focus_state_t *state) {
    return state != NULL ? state->ids.focused : 0U;
}

mano_widget_id_t
mano_focus_state_touch_capture(const mano_focus_state_t *state) {
    return state != NULL ? state->ids.touch_capture : 0U;
}

mano_widget_id_t
mano_focus_state_text_focus_id(const mano_focus_state_t *state) {
    return state != NULL ? state->text.id : 0U;
}

mano_rect_t mano_focus_state_text_focus_box(const mano_focus_state_t *state) {
    if (state == NULL) {
        const mano_rect_t empty = {0.0F, 0.0F, 0.0F, 0.0F};
        return empty;
    }

    return state->text.box;
}

float mano_focus_state_text_focus_cursor(const mano_focus_state_t *state) {
    return state != NULL ? state->text.cursor : 0.0F;
}

mano_rect_t mano_focus_state_text_focus_caret(const mano_focus_state_t *state) {
    if (state == NULL) {
        const mano_rect_t empty = {0.0F, 0.0F, 0.0F, 0.0F};
        return empty;
    }

    return state->text.caret;
}
