#ifndef MANO_GAME_UI_SCRIPT_EDIT_CHROME_TYPES_H
#define MANO_GAME_UI_SCRIPT_EDIT_CHROME_TYPES_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/text_list_types.h"

/// Callback applying a picked dropdown option.
typedef void (*mano_script_pick_fn)(int index, void *user);

/// The chrome subset of `mano_button_style`: which accent the button wears,
/// whether it is destructive, whether it takes input, and its font size.
typedef struct mano_script_chrome_look {
    bool primary;
    bool danger;
    bool enabled;
    int size;
} mano_script_chrome_look_t;

/// The insets a dropdown keeps for its label text and arrow.
typedef struct mano_script_dropdown_insets {
    float pad_left;
    float pad_right;
    float arrow_right;
} mano_script_dropdown_insets_t;

/// The scroll region a dropdown lives in and the control that region clips.
typedef struct mano_script_dropdown_clip {
    mano_rect_t view;
    mano_rect_t value_box;
} mano_script_dropdown_clip_t;

#endif // MANO_GAME_UI_SCRIPT_EDIT_CHROME_TYPES_H
