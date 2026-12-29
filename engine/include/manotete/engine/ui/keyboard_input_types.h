#ifndef MANO_ENGINE_UI_KEYBOARD_INPUT_TYPES_H
#define MANO_ENGINE_UI_KEYBOARD_INPUT_TYPES_H

#include <stddef.h>

#include "manotete/engine/ui/widget_common.h"

/// Key presses and committed and provisional text queued for one frame. The
/// context fills one of these while it drains the platform queue and swaps it
/// into the frame, so the blocks stay allocated across frames; the three
/// blocks are owned by the caller and freed with
/// `mano_keyboard_values_release`.
typedef struct mano_keyboard_values {
    mano_key_event_t *keys;
    size_t keys_count;
    size_t keys_capacity;

    /// Committed text typed this frame; NUL-terminated.
    char *text_input;

    size_t text_input_size;
    size_t text_input_capacity;

    /// Provisional input-method text still being composed; NUL-terminated.
    char *composition;

    size_t composition_size;
    size_t composition_capacity;
} mano_keyboard_values_t;

#endif // MANO_ENGINE_UI_KEYBOARD_INPUT_TYPES_H
