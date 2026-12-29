#ifndef MANO_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_MODAL_H
#define MANO_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_MODAL_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/character_edit_fields.h"
#include "manotete/game/ui/modal_metrics.h"

#define MANO_CHARACTER_EXPRESSION_PREVIEW_HEIGHT 220.0F
#define MANO_CHARACTER_EXPRESSION_PANEL_WIDTH 460.0F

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

/// Measures the modal body from the fonts the current bake provides.
mano_character_expression_modal_layout_t
mano_character_edit_expression_modal_measure(mano_frame_t *frame,
                                             bool has_message);

/// Draws the name field and the sprite preview under it.
void mano_character_edit_expression_modal_draw_name_and_preview(
    mano_game_t *game, mano_frame_t *frame, mano_rect_t content,
    const mano_character_name_preview_row_t *row, float alpha);

/// Draws the import button, the non-humanoid toggle and the message line.
void mano_character_edit_expression_modal_draw_controls(
    mano_game_t *game, mano_frame_t *frame, mano_rect_t content,
    float track_width, float preview_bottom,
    const mano_character_expression_modal_layout_t *metrics, float alpha);

/// Draws the footer and applies or cancels the modal when it answers.
void mano_character_edit_expression_modal_draw_footer(mano_game_t *game,
                                                      mano_frame_t *frame,
                                                      mano_rect_t content,
                                                      float footer_top,
                                                      float alpha, bool ready);

/// Opens the modal on a new or an existing expression.
void mano_character_edit_expression_modal_open(mano_game_t *game,
                                               mano_character_state_t *view,
                                               bool is_new, size_t index);

/// Closes the modal, dropping the draft it held.
void mano_character_edit_expression_modal_close(mano_game_t *game);

/// Stores the draft as a new or edited expression and closes once saved.
void mano_character_edit_expression_modal_apply(mano_game_t *game);

#endif // MANO_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_MODAL_H
