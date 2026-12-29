#include "manotete/game/ui/character_edit_form.h"

#include "manotete/game/ui/form.h"

void mano_character_edit_draw_fields(
    mano_game_t *game, mano_frame_t *frame, mano_character_state_t *view,
    mano_character_t *entry, mano_rect_t content,
    const mano_character_edit_metrics_t *metrics, mano_panel_block_t *covered) {
    const mano_row_share_t share = {0.0F};

    const mano_row_boxes_t name_row =
        mano_form_split_row(content, metrics->name_top, share);

    const mano_row_boxes_t color_row =
        mano_form_split_row(content, metrics->color_top, share);

    const mano_row_boxes_t gender_row =
        mano_form_split_row(content, metrics->gender_top, share);

    const mano_row_boxes_t tts_row =
        mano_form_split_row(content, metrics->tts_top, share);

    mano_character_edit_draw_labels(frame, name_row.label, color_row.label,
                                    gender_row.label, tts_row.label);

    mano_character_edit_draw_name_and_color(
        game, frame, view, entry, name_row.control, color_row.control, metrics);

    mano_character_edit_draw_gender_dropdown(game, frame, view, entry,
                                             gender_row.control, covered);

    mano_character_edit_draw_tts_and_terms(game, frame, view, entry,
                                           tts_row.control, metrics, covered);
}
