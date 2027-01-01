#ifndef MANO_GAME_UI_SCRIPT_EDIT_TEXT_AREA_H
#define MANO_GAME_UI_SCRIPT_EDIT_TEXT_AREA_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"

typedef struct mano_script_state mano_script_state_t;

/// Draws the multi-line dialogue editor of the editor state; reports whether
/// the text changed.
bool mano_script_edit_chrome_text_area(const mano_frame_t *frame,
                                       mano_widget_id_t id, mano_rect_t box,
                                       const mano_script_state_t *editor,
                                       bool enabled, float alpha);

#endif // MANO_GAME_UI_SCRIPT_EDIT_TEXT_AREA_H
