#ifndef MANO_GAME_UI_CHARACTER_EDIT_TERMS_H
#define MANO_GAME_UI_CHARACTER_EDIT_TERMS_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/character_edit_fields_types.h"

typedef struct mano_game mano_game_t;

/// Draws the terms field row: its label and the button that opens the terms
/// modal after snapshotting the character's current terms.
void mano_character_edit_draw_terms_field(
    const mano_game_t *game, const mano_frame_t *frame,
    mano_character_state_t *view, mano_rect_t content,
    const mano_character_edit_metrics_t *metrics);

/// Draws the centered terminology modal.
void mano_character_edit_draw_terms_modal(const mano_game_t *game,
                                          const mano_frame_t *frame,
                                          float opacity, bool interactive);

/// Cancels the terms modal and restores the snapshot taken when it opened.
void mano_character_edit_close_terms_modal(const mano_game_t *game);

/// Saves the terms and closes the terms modal.
void mano_character_edit_confirm_terms_modal(const mano_game_t *game);

/// Replaces the character's terms from the editor's flat (source, target) list.
void mano_character_edit_terms_restore(const mano_game_t *game);

#endif // MANO_GAME_UI_CHARACTER_EDIT_TERMS_H
