#ifndef MANO_GAME_UI_CHARACTER_EDIT_PAGE_H
#define MANO_GAME_UI_CHARACTER_EDIT_PAGE_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/character_edit_fields.h"

typedef struct mano_game mano_game_t;
typedef struct mano_character mano_character_t;

/// @return Height of the fixed persona editor box in dp.
float mano_character_edit_persona_box_height(const mano_frame_t *frame);

/// Draws the persona label and the multi-line box bound to the character.
void mano_character_edit_draw_persona_field(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_character_state_t *view, mano_character_t *entry,
    mano_rect_t content, const mano_character_edit_metrics_t *metrics);

/// @return True when any character dialog or overlay holds this screen's input.
bool mano_character_edit_dialog_blocking(const mano_game_t *game,
                                         const mano_character_state_t *view);

/// Escape leaves a focused field first, then the open dropdowns.
void mano_character_edit_handle_escape(const mano_frame_t *frame,
                                       mano_character_state_t *view);

/// Freezes each dialog's fade target from this frame's open flags.
void mano_character_edit_latch_modal_targets(
    const mano_game_t *game, const mano_character_state_t *view);

/// Advances the fade of every character dialog one frame.
void mano_character_edit_advance_modals(const mano_frame_t *frame,
                                        const mano_character_state_t *view);

#endif // MANO_GAME_UI_CHARACTER_EDIT_PAGE_H
