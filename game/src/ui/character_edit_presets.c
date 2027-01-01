#include "manotete/game/ui/character_edit_presets.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/button_widget.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/character.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/character_edit_presets_commit.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/preset_voice_row.h"
#include "manotete/game/ui/screen.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

void mano_character_edit_set_presets_message(const mano_game_t *game,
                                             const char *key, size_t key_size) {
    const char *message = mano_locale_tr(mano_locale_instance(), key, key_size);

    mano_screen_store_text(
        mano_game_character_editor(game)->presets_message,
        sizeof(mano_game_character_editor(game)->presets_message), message,
        message != NULL ? strlen(message) : 0U);
}

void mano_character_edit_reset_preset_editors(const mano_frame_t *frame) {
    mano_scroll_widget_text_reset(mano_frame_scrolling(frame),
                                  mano_widget_key("preset-name", 11U));

    mano_scroll_widget_text_reset(mano_frame_scrolling(frame),
                                  mano_widget_key("preset-speech", 13U));
}

void mano_character_edit_draw_presets_field(
    const mano_game_t *game, const mano_frame_t *frame, mano_rect_t content,
    const mano_character_edit_metrics_t *metrics) {
    const char *label = TR("presetsField");

    const mano_form_field_row_t row_spec = {
        .area = content,
        .top = metrics->presets_top,
        .share = {0.0F},
        .label = label,
        .label_size = label != NULL ? strlen(label) : 0U,
        .opacity = 1.0F,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t row = mano_form_field_row_begin(frame, &row_spec);

    const char *title = TR("presetsTitle");

    const float width = mano_screen_button_width(
                            frame, title, title != NULL ? strlen(title) : 0U,
                            (mano_button_metrics_t){MANO_THEME_BODY_SIZE, 12.0F,
                                                    MANO_ROW_HEIGHT}) +

                        MANO_PRESETS_SIDE_BUTTON_EXTRA;

    if (mano_button_widget_button(
            mano_frame_buttons(frame), mano_widget_key("char-presets", 12U),
            (mano_rect_t){row.control.x, metrics->presets_top, width,
                          MANO_ROW_HEIGHT},
            title, title != NULL ? strlen(title) : 0U, NULL)) {
        mano_character_edit_open_presets_modal(game, frame);
    }
}

static void stop_preview(mano_game_t *game) {
    mano_character_state_t *view = mano_game_character_view(game);

    if (view != NULL && view->preset_preview != NULL) {
        mano_voice_preview_stop(view->preset_preview);
        free(view->preset_preview_source);
        view->preset_preview_source = NULL;
    }
}

void mano_character_edit_close_presets_modal(const mano_game_t *game) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);

    if (!editor->presets_modal_open) {
        return;
    }

    stop_preview(game);

    mano_character_t *entry = mano_game_current_character(game);

    if (entry != NULL) {
        mano_character_edit_presets_snapshot_restore(game, entry);
        (void)mano_store_character_save(mano_game_data(game), entry);
    }

    for (size_t index = 0U; index < editor->presets_created_voices.count;
         ++index) {
        const char *relative = editor->presets_created_voices.items[index];
        mano_character_edit_remove_voice_file(game, relative, strlen(relative));
    }

    mano_text_list_clear(&editor->presets_created_voices);
    editor->presets_modal_open = false;
}

void mano_character_edit_confirm_presets_modal(const mano_game_t *game) {
    mano_character_editor_state_t *editor = mano_game_character_editor(game);
    mano_character_t *entry = mano_game_current_character(game);

    if (!editor->presets_modal_open || entry == NULL) {
        return;
    }

    if (!mano_character_edit_presets_valid(game, entry)) {
        return;
    }

    for (size_t index = 0U; index < mano_character_preset_count(entry);
         ++index) {
        mano_preset_t *item = mano_character_preset_at(entry, index);
        const char *name = item->name != NULL ? item->name : "";
        const mano_text_result_t trimmed = mano_name_trim(name, strlen(name));

        if (trimmed.status == MANO_OK && trimmed.text != NULL) {
            char *owned =
                mano_ui_text_duplicate(trimmed.text, strlen(trimmed.text));

            if (owned != NULL) {
                free(item->name);
                item->name = owned;
            }
        }

        free(trimmed.text);
    }

    mano_text_list_t stale;
    mano_text_list_init(&stale);

    for (size_t index = 0U; index < editor->presets_snapshot.count; ++index) {
        if (index % 3U == 2U) {
            (void)mano_text_list_push(
                &stale, editor->presets_snapshot.items[index],
                strlen(editor->presets_snapshot.items[index]));
        }
    }

    for (size_t index = 0U; index < editor->presets_created_voices.count;
         ++index) {
        const char *relative = editor->presets_created_voices.items[index];
        (void)mano_text_list_push(&stale, relative, strlen(relative));
    }

    mano_character_edit_remove_unreferenced_voices(game, entry, &stale);
    mano_text_list_destroy(&stale);

    if (!mano_store_character_save(mano_game_data(game), entry)) {
        mano_character_edit_set_presets_message(game, "errSaveFailed",
                                                sizeof("errSaveFailed") - 1U);

        return;
    }

    stop_preview(game);
    mano_text_list_clear(&editor->presets_created_voices);
    editor->presets_modal_open = false;
}
