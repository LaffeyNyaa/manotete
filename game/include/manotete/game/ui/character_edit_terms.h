#ifndef MANO_GAME_UI_CHARACTER_EDIT_TERMS_H
#define MANO_GAME_UI_CHARACTER_EDIT_TERMS_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"

typedef struct mano_game mano_game_t;

/// Draws the centered terminology modal.
void mano_character_edit_draw_terms_modal(mano_game_t *game,
                                          mano_frame_t *frame, float opacity,
                                          bool interactive);

/// Cancels the terms modal and restores the snapshot taken when it opened.
void mano_character_edit_close_terms_modal(mano_game_t *game);

/// Saves the terms and closes the terms modal.
void mano_character_edit_confirm_terms_modal(mano_game_t *game);

/// Replaces the character's terms from the editor's flat (source, target) list.
void mano_character_edit_terms_restore(mano_game_t *game);

#endif // MANO_GAME_UI_CHARACTER_EDIT_TERMS_H
