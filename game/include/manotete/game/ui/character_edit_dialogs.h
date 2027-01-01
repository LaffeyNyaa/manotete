#ifndef MANO_GAME_UI_CHARACTER_EDIT_DIALOGS_H
#define MANO_GAME_UI_CHARACTER_EDIT_DIALOGS_H

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/character_edit_fields.h"

typedef struct mano_game mano_game_t;

/// Draws the shared deletion and package message dialogs over the character
/// editor and applies their answers.
void mano_character_edit_update_dialogs(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        mano_character_state_t *view);

#endif // MANO_GAME_UI_CHARACTER_EDIT_DIALOGS_H
