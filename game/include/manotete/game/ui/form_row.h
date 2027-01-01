#ifndef MANO_GAME_UI_FORM_ROW_H
#define MANO_GAME_UI_FORM_ROW_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/form_row_types.h"
#include "manotete/game/ui/form_types.h"

/// Splits the row at `spec->top` and draws its caption in the label half,
/// shortened with a trailing ellipsis when it overflows.
/// @return The label and control boxes; the caller places its control inside
/// `control`.
mano_row_boxes_t mano_form_field_row_begin(const mano_frame_t *frame,
                                           const mano_form_field_row_t *spec);

/// Draws a checkbox row: the caption, the checkbox square and the whole row
/// band as the hit target. Hovering or pressing the label lights the square
/// and a completed press toggles the value.
/// @return True when a press flipped the value this frame.
bool mano_form_check_row(const mano_frame_t *frame,
                         const mano_form_check_row_t *spec);

#endif // MANO_GAME_UI_FORM_ROW_H
