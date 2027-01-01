#ifndef MANO_GAME_UI_SCRIPT_EDIT_ACTIONS_H
#define MANO_GAME_UI_SCRIPT_EDIT_ACTIONS_H

#include "manotete/engine/ui/frame.h"

typedef struct mano_game mano_game_t;

/// Completes the typing line on the stage first, then advances the preview.
void mano_script_edit_actions_handle_stage_click(const mano_game_t *game,
                                                 const mano_frame_t *frame);

/// Closes the topmost modal, if one is open.
void mano_script_edit_actions_close_modal(const mano_game_t *game);

#endif // MANO_GAME_UI_SCRIPT_EDIT_ACTIONS_H
