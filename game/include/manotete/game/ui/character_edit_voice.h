#ifndef MANO_GAME_UI_CHARACTER_EDIT_VOICE_H
#define MANO_GAME_UI_CHARACTER_EDIT_VOICE_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/character_edit_fields.h"

typedef struct mano_game mano_game_t;
typedef struct mano_character mano_character_t;

/// Opens the voice configuration modal, snapshotting the voice fields.
void mano_character_edit_open_tone_modal(const mano_game_t *game);

/// Saves and closes the tone modal.
void mano_character_edit_confirm_tone_modal(const mano_game_t *game);

/// Restores the snapshots and closes the tone modal.
void mano_character_edit_close_tone_modal(const mano_game_t *game);

/// Draws the tone button row on the character edit page.
void mano_character_edit_draw_tone_field(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         mano_rect_t content, float top);

/// Draws the voice configuration modal.
void mano_character_edit_draw_tone_modal(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         float opacity, bool interactive);

/// Draws the inline edit message under the character form.
void mano_character_edit_draw_edit_message(const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           mano_rect_t content, float top);

#endif // MANO_GAME_UI_CHARACTER_EDIT_VOICE_H
