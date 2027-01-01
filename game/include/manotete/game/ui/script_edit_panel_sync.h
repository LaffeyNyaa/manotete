#ifndef MANO_GAME_UI_SCRIPT_EDIT_PANEL_SYNC_H
#define MANO_GAME_UI_SCRIPT_EDIT_PANEL_SYNC_H

#include "manotete/game/data/script_types.h"

typedef struct mano_script_state mano_script_state_t;

/// Reloads the editable text when the selection moved since the last frame.
void mano_script_edit_panel_sync_line_text(const mano_script_state_t *state,
                                           const mano_script_line_t *line);

#endif // MANO_GAME_UI_SCRIPT_EDIT_PANEL_SYNC_H
