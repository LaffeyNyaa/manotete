#ifndef MANO_ENGINE_UI_POINTER_INPUT_TYPES_H
#define MANO_ENGINE_UI_POINTER_INPUT_TYPES_H

#include <stdbool.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/widget_common.h"

/// Button transitions of one frame, bundled so a flag can never land in
/// another flag's slot.
typedef struct mano_mouse_flags {
    bool down;
    bool pressed;
    bool released;
    bool right_pressed;
    bool middle_pressed;
    bool middle_down;
} mano_mouse_flags_t;

/// One frame's wheel motion: the notches accumulated this frame and whether a
/// scrolling surface already claimed them.
typedef struct mano_wheel_state {
    float step;
    bool used;
} mano_wheel_state_t;

/// Everything the pointer and touch contribute to one frame.
typedef struct mano_pointer_values {
    mano_point_t mouse;
    mano_mouse_flags_t buttons;
    mano_wheel_state_t wheel;
    mano_touch_gesture_t touch;
} mano_pointer_values_t;

#endif // MANO_ENGINE_UI_POINTER_INPUT_TYPES_H
