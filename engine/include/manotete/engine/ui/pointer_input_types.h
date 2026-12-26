#ifndef MANOTETE_ENGINE_UI_POINTER_INPUT_TYPES_H
#define MANOTETE_ENGINE_UI_POINTER_INPUT_TYPES_H

#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"

namespace manotete::engine::ui {
/// Button transitions of one frame, bundled so a flag can never land in
/// another flag's slot.
struct mouse_flags {
    bool down = false;
    bool pressed = false;
    bool released = false;
    bool right_pressed = false;
    bool middle_pressed = false;
    bool middle_down = false;
};

struct wheel_state {
    float step = 0.0F;
    bool used = false;
};

/// Everything the pointer and touch contribute to one frame.
struct pointer_values {
    point mouse{};
    mouse_flags buttons;
    wheel_state wheel;
    touch_gesture touch;
};
} // namespace manotete::engine::ui

#endif // MANOTETE_ENGINE_UI_POINTER_INPUT_TYPES_H
