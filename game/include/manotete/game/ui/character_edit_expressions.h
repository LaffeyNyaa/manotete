#ifndef MANO_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_H
#define MANO_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/character_edit_fields.h"

typedef struct mano_game mano_game_t;
typedef struct mano_character mano_character_t;

/// Draws the centered expression modal.
void mano_character_edit_draw_expression_modal(const mano_game_t *game,
                                               const mano_frame_t *frame,
                                               float opacity, bool interactive);

/// Draws the expression section title and the reorderable card grid.
void mano_character_edit_draw_expressions(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_character_state_t *view, mano_character_t *entry,
    mano_rect_t content, const mano_character_edit_metrics_t *metrics,
    bool assets_ready);

#endif // MANO_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_H
