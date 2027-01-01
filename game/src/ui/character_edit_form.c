#include "manotete/game/ui/character_edit_form.h"

#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

static mano_row_boxes_t field_row(mano_frame_t *frame, mano_rect_t content,
                                  float top, const char *label) {
    const mano_form_field_row_t spec = {
        .area = content,
        .top = top,
        .share = {0.0F},
        .label = label,
        .label_size = label != NULL ? strlen(label) : 0U,
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    return mano_form_field_row_begin(frame, &spec);
}

void mano_character_edit_draw_fields(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_character_state_t *view, mano_character_t *entry,
    mano_rect_t content, const mano_character_edit_metrics_t *metrics,
    const mano_panel_block_t *covered) {
    const mano_row_boxes_t name_row =
        field_row(frame, content, metrics->name_top, TR("characterName"));

    const mano_row_boxes_t color_row = field_row(
        frame, content, metrics->color_top, TR("characterThemeColor"));

    const mano_row_boxes_t gender_row =
        field_row(frame, content, metrics->gender_top, TR("characterGender"));

    const mano_row_boxes_t tts_row =
        field_row(frame, content, metrics->tts_top, TR("characterTtsLanguage"));

    mano_character_edit_draw_name_and_color(
        game, frame, view, entry, name_row.control, color_row.control, metrics);

    mano_character_edit_draw_gender_dropdown(game, frame, view, entry,
                                             gender_row.control, covered);

    mano_character_edit_draw_tts_dropdown(game, frame, view, entry,
                                          tts_row.control, covered);
}
