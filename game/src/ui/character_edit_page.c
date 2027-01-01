#include "manotete/game/ui/character_edit_page.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_area_widget.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

float mano_character_edit_persona_box_height(const mano_frame_t *frame) {
    const mano_text_style_t style =
        mano_make_text_style(MANO_THEME_BODY_SIZE, mano_theme_body_text,
                             MANO_TEXT_ALIGN_LEFT, 0.0F, MANO_FONT_FACE_BODY);

    const float line = mano_text_engine_line_height(
        mano_surface_painter_text(mano_frame_surfaces(frame)), &style);

    return (2.0F * MANO_TEXT_BOX_PADDING_Y) +
           ((float)MANO_CHARACTER_PERSONA_BOX_LINES * line) +
           ((float)(MANO_CHARACTER_PERSONA_BOX_LINES - 1U) * style.line_gap);
}

void mano_character_edit_draw_persona_field(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_character_state_t *view, mano_character_t *entry,
    mano_rect_t content, const mano_character_edit_metrics_t *metrics) {
    const char *label = TR("characterPersona");

    const mano_form_field_row_t row_spec = {
        .area = content,
        .top = metrics->persona_top,
        .share = {0.0F},
        .label = label,
        .label_size = label != NULL ? strlen(label) : 0U,
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t row = mano_form_field_row_begin(frame, &row_spec);

    const mano_rect_t box = {
        row.control.x,
        metrics->persona_top,
        row.control.w,
        mano_character_edit_persona_box_height(frame),
    };

    const mano_text_input_result_t result = mano_text_area_widget_text_area(
        mano_frame_text_areas(frame), mano_widget_key("char-persona", 12), box,
        &view->persona, MANO_CHARACTER_PERSONA_CAPACITY - 1U, true, 1.0F);

    if (result.changed) {
        free(entry->persona);

        entry->persona =
            mano_ui_text_duplicate(view->persona.data, view->persona.size);

        (void)mano_store_character_save(mano_game_data(game), entry);
    }
}

bool mano_character_edit_dialog_blocking(const mano_game_t *game,
                                         const mano_character_state_t *view) {
    const bool fading = mano_fade_visible(&view->expression_modal) ||
                        mano_fade_visible(&view->terms_modal) ||
                        mano_fade_visible(&view->presets_modal) ||
                        mano_fade_visible(&view->tone_modal) ||
                        mano_fade_visible(&view->delete_modal) ||
                        mano_fade_visible(&view->package_message_modal);

    const mano_character_editor_state_t *editor =
        mano_game_character_editor(game);

    return editor->expression_modal_open || editor->terms_modal_open ||
           editor->presets_modal_open || editor->tone_modal_open ||
           *mano_game_delete_confirm_open(game) ||
           mano_package_flow_active_modal(mano_game_packages(game)) !=
               MANO_PACKAGE_MODAL_NONE ||
           fading;
}

void mano_character_edit_handle_escape(const mano_frame_t *frame,
                                       mano_character_state_t *view) {
    if (!mano_focus_state_interactive(mano_frame_focus(frame)) ||
        !mano_screen_escape_pressed(frame)) {
        return;
    }

    if (mano_focus_state_focus_id(mano_frame_focus(frame)) != 0U) {
        (void)mano_screen_consume_escape(frame);
        mano_focus_state_set_focus_id(mano_frame_focus(frame), 0U);
        return;
    }

    if (view->gender_open || view->tts_open) {
        (void)mano_screen_consume_escape(frame);
        view->gender_open = false;
        view->tts_open = false;
    }
}

void mano_character_edit_latch_modal_targets(
    const mano_game_t *game, const mano_character_state_t *view) {
    const mano_character_editor_state_t *editor =
        mano_game_character_editor(game);

    mano_fade_sync(&view->expression_modal, editor->expression_modal_open);
    mano_fade_sync(&view->terms_modal, editor->terms_modal_open);
    mano_fade_sync(&view->presets_modal, editor->presets_modal_open);
    mano_fade_sync(&view->tone_modal, editor->tone_modal_open);
    mano_fade_sync(&view->delete_modal, *mano_game_delete_confirm_open(game));

    mano_fade_sync(&view->package_message_modal,
                   mano_package_flow_active_modal(mano_game_packages(game)) ==
                       MANO_PACKAGE_MODAL_MESSAGE);
}

void mano_character_edit_advance_modals(const mano_frame_t *frame,
                                        const mano_character_state_t *view) {
    mano_screen_advance_fade(frame, &view->expression_modal);
    mano_screen_advance_fade(frame, &view->terms_modal);
    mano_screen_advance_fade(frame, &view->presets_modal);
    mano_screen_advance_fade(frame, &view->tone_modal);
    mano_screen_advance_fade(frame, &view->delete_modal);
    mano_screen_advance_fade(frame, &view->package_message_modal);
}
