#ifndef MANO_GAME_UI_CHARACTER_EDIT_FORM_H
#define MANO_GAME_UI_CHARACTER_EDIT_FORM_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/character_edit_fields.h"

typedef struct mano_game mano_game_t;
typedef struct mano_character mano_character_t;
typedef struct mano_panel_block mano_panel_block_t;

/// Draws the four bound fields of the character form: name, theme color,
/// gender dropdown and speech language dropdown.
void mano_character_edit_draw_fields(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_character_state_t *view, mano_character_t *entry,
    mano_rect_t content, const mano_character_edit_metrics_t *metrics,
    const mano_panel_block_t *covered);

#endif // MANO_GAME_UI_CHARACTER_EDIT_FORM_H
