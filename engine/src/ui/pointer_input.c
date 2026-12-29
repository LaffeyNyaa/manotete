#include "manotete/engine/ui/pointer_input.h"

#include <stdbool.h>
#include <stdlib.h>

#include "manotete/engine/ui/pointer_input_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/widget_common.h"

struct mano_pointer_input {
    mano_point_t mouse;
    mano_mouse_flags_t buttons;
    mano_wheel_state_t wheel;
    mano_touch_gesture_t touch;
    mano_rect_t popup_wheel_area;
    mano_rect_t text_scroll_area;
};

static const mano_rect_t EMPTY_AREA = {0.0F, 0.0F, 0.0F, 0.0F};

mano_pointer_input_t *mano_pointer_input_create(void) {
    return calloc(1U, sizeof(mano_pointer_input_t));
}

void mano_pointer_input_destroy(mano_pointer_input_t *input) { free(input); }

void mano_pointer_input_set(mano_pointer_input_t *input,
                            mano_pointer_values_t values) {
    if (input == NULL) {
        return;
    }

    input->mouse = values.mouse;
    input->buttons = values.buttons;
    input->wheel = values.wheel;
    input->touch = values.touch;
}

void mano_pointer_input_set_mouse(mano_pointer_input_t *input,
                                  mano_point_t value) {
    if (input != NULL) {
        input->mouse = value;
    }
}

void mano_pointer_input_set_buttons(mano_pointer_input_t *input,
                                    mano_mouse_flags_t value) {
    if (input != NULL) {
        input->buttons = value;
    }
}

void mano_pointer_input_set_wheel(mano_pointer_input_t *input,
                                  mano_wheel_state_t value) {
    if (input != NULL) {
        input->wheel = value;
    }
}

void mano_pointer_input_set_wheel_used(mano_pointer_input_t *input,
                                       bool value) {
    if (input != NULL) {
        input->wheel.used = value;
    }
}

void mano_pointer_input_set_touch(mano_pointer_input_t *input,
                                  mano_touch_gesture_t value) {
    if (input != NULL) {
        input->touch = value;
    }
}

void mano_pointer_input_set_popup_wheel_area(mano_pointer_input_t *input,
                                             mano_rect_t value) {
    if (input != NULL) {
        input->popup_wheel_area = value;
    }
}

void mano_pointer_input_set_text_scroll_area(mano_pointer_input_t *input,
                                             mano_rect_t value) {
    if (input != NULL) {
        input->text_scroll_area = value;
    }
}

void mano_pointer_input_clear_areas(mano_pointer_input_t *input) {
    if (input == NULL) {
        return;
    }

    input->popup_wheel_area = EMPTY_AREA;
    input->text_scroll_area = EMPTY_AREA;
}

void mano_pointer_input_clear_pan(mano_pointer_input_t *input) {
    if (input == NULL) {
        return;
    }

    input->touch.panning = false;
    input->touch.pan_delta = (mano_point_t){0.0F, 0.0F};
}

mano_point_t mano_pointer_input_mouse(const mano_pointer_input_t *input) {
    if (input == NULL) {
        return (mano_point_t){0.0F, 0.0F};
    }

    return input->mouse;
}

mano_mouse_flags_t
mano_pointer_input_buttons(const mano_pointer_input_t *input) {
    if (input == NULL) {
        return (mano_mouse_flags_t){0};
    }

    return input->buttons;
}

mano_wheel_state_t mano_pointer_input_wheel(const mano_pointer_input_t *input) {
    if (input == NULL) {
        return (mano_wheel_state_t){0};
    }

    return input->wheel;
}

mano_touch_gesture_t
mano_pointer_input_touch(const mano_pointer_input_t *input) {
    if (input == NULL) {
        return (mano_touch_gesture_t){0};
    }

    return input->touch;
}

mano_rect_t
mano_pointer_input_popup_wheel_area(const mano_pointer_input_t *input) {
    if (input == NULL) {
        return EMPTY_AREA;
    }

    return input->popup_wheel_area;
}

mano_rect_t
mano_pointer_input_text_scroll_area(const mano_pointer_input_t *input) {
    if (input == NULL) {
        return EMPTY_AREA;
    }

    return input->text_scroll_area;
}
