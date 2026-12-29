#ifndef MANO_GAME_UI_CHARACTER_EDIT_TERMS_MODAL_H
#define MANO_GAME_UI_CHARACTER_EDIT_TERMS_MODAL_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/modal_metrics.h"

typedef struct mano_game mano_game_t;
typedef struct mano_character mano_character_t;

/// Widths and fade of one term row.
typedef struct mano_term_row_metrics {
    float input_width;
    float delete_width;
    float alpha;
} mano_term_row_metrics_t;

/// Pure layout measurements of the terms modal.
typedef struct mano_terms_layout {
    float line;
    float notice_height;
    float header_row_height;
    float row_pitch;
    float rows_height;
    float add_width;
    float delete_width;
    float row_width;
    float input_width;
    mano_modal_list_layout_t list;
    bool empty;
    bool has_notice;
} mano_terms_layout_t;

/// Measures the row pitch, button widths and list layout.
mano_terms_layout_t mano_character_edit_terms_modal_measure(mano_frame_t *frame,
                                                            size_t count);

/// Draws the Add button and the two column captions.
void mano_character_edit_terms_modal_draw_header(
    mano_frame_t *frame, mano_rect_t content,
    const mano_terms_layout_t *metrics, float alpha, bool at_capacity,
    mano_character_t *entry);

/// Draws every term row and removes the one whose delete button answered.
void mano_character_edit_terms_modal_draw_rows(
    mano_frame_t *frame, mano_game_t *game, mano_character_t *entry,
    mano_rect_t list_box, const mano_terms_layout_t *metrics, float alpha);

/// Draws the hint a full or empty list shows under the rows.
void mano_character_edit_terms_modal_draw_notice(
    mano_frame_t *frame, mano_rect_t list_box,
    const mano_terms_layout_t *metrics, float alpha);

/// Draws the footer and confirms or cancels the modal when it answers.
void mano_character_edit_terms_modal_draw_footer(
    mano_frame_t *frame, mano_game_t *game, mano_rect_t content,
    const mano_modal_list_layout_t *layout, float alpha, bool ready);

/// Draws one term row; @return true when its delete button answered.
bool mano_character_edit_terms_modal_draw_term_row(
    mano_frame_t *frame, mano_character_t *entry, size_t index, mano_rect_t row,
    const mano_term_row_metrics_t *metrics);

#endif // MANO_GAME_UI_CHARACTER_EDIT_TERMS_MODAL_H
