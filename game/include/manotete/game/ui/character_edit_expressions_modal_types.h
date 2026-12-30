#ifndef MANO_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_MODAL_TYPES_H
#define MANO_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_MODAL_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/character_edit_fields.h"
#include "manotete/game/ui/modal_metrics.h"

/// Measured body of the expression modal.
typedef struct mano_character_expression_modal_layout {
    float message_line;
    mano_modal_list_layout_t list;
} mano_character_expression_modal_layout_t;

/// The name row and preview anchor of the expression editor.
typedef struct mano_character_name_preview_row {
    float track_width;
    float row_top;
} mano_character_name_preview_row_t;

typedef struct mano_game mano_game_t;

typedef struct mano_character_state mano_character_state_t;

#endif // MANO_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_MODAL_TYPES_H
