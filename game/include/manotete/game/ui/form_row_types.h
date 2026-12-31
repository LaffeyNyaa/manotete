#ifndef MANO_GAME_UI_FORM_ROW_TYPES_H
#define MANO_GAME_UI_FORM_ROW_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/form_types.h"

/// One labelled form row: a caption on the left and a control column on the
/// right, split by `share` at `top` inside `area`.
typedef struct mano_form_field_row {
    mano_rect_t area;
    float top;
    mano_row_share_t share;
    const char *label;
    size_t label_size;
    float opacity;
    float caption_shift;
} mano_form_field_row_t;

/// One checkbox row: the label occupies the left share and the checkbox sits
/// at the start of the control column. The whole row band takes the click and
/// drives the checkbox's hover and press, while only the square animates.
typedef struct mano_form_check_row {
    mano_rect_t area;
    float top;
    mano_row_share_t share;
    mano_widget_id_t id;
    const char *label;
    size_t label_size;
    bool value;
    bool enabled;
    float opacity;
    float caption_shift;
} mano_form_check_row_t;

#endif // MANO_GAME_UI_FORM_ROW_TYPES_H
