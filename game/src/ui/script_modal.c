#include "manotete/game/ui/script_modal.h"

#include <stddef.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_editor_host.h"

bool mano_script_close_dialogs(mano_script_state_t *state) {
    if (mano_script_state_message_modal(state)->target > 0.0F) {
        mano_fade_sync(mano_script_state_message_modal(state), false);
        return true;
    }

    if (mano_script_state_delete_modal(state)->target > 0.0F) {
        mano_fade_sync(mano_script_state_delete_modal(state), false);
        return true;
    }

    if (mano_script_state_create_modal(state)->target > 0.0F) {
        mano_fade_sync(mano_script_state_create_modal(state), false);
        mano_script_state_set_create_map_open(state, false);
        return true;
    }

    if (mano_script_state_rename_modal(state)->target > 0.0F) {
        mano_fade_sync(mano_script_state_rename_modal(state), false);
        return true;
    }

    return false;
}

void mano_script_editor_host_draw_script_delete(
    const mano_script_editor_host_t *host, mano_frame_t *frame,
    bool interactive) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_script_state_t *state = mano_game_script_view(game);
    mano_fade_t *modal = mano_script_state_delete_modal(state);

    mano_screen_advance_fade(frame, modal);

    if (!mano_fade_visible(modal)) {
        return;
    }

    const bool scene_delete = mano_script_state_delete_target(state) == 0;
    const mano_locale_t *locale = mano_locale_instance();

    const char *title = mano_locale_tr(locale,
                                       scene_delete ? "scriptDeleteSceneTitle"
                                                    : "scriptDeleteLineTitle",
                                       scene_delete ? 21 : 19);

    const char *body = mano_locale_tr(locale,
                                      scene_delete ? "scriptDeleteSceneConfirm"
                                                   : "scriptDeleteLineConfirm",
                                      scene_delete ? 24 : 22);

    const char *confirm = mano_locale_tr(locale, "commonDelete", 12);

    const mano_card_dialog_action_t action = mano_cards_draw_package_modal(
        frame, modal->current, interactive, title, strlen(title), body,
        strlen(body), confirm, strlen(confirm), true, true);

    if (action == MANO_CARD_DIALOG_ACTION_NONE) {
        return;
    }

    mano_fade_sync(modal, false);

    if (action == MANO_CARD_DIALOG_ACTION_CANCEL) {
        return;
    }

    mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    if (script == NULL) {
        return;
    }

    const size_t scene_index = mano_script_state_scene_index(state);

    if (mano_script_state_delete_target(state) == 0 &&
        scene_index < script->scenes.count) {
        mano_script_document_scene_remove(script, scene_index);

        mano_script_state_set_scene_index(
            state,
            scene_index < script->scenes.count
                ? scene_index
                : (script->scenes.count > 0 ? script->scenes.count - 1U : 0U));

        // The removed scene took the old dialogue selection with it.
        mano_script_state_set_line_index(state, 0);
        mano_script_state_set_has_text_scene(state, false);
        mano_script_state_set_has_text_line(state, false);
        mano_script_editor_host_reset_column_scroll(host);
        mano_script_editor_host_save_script(host);
    } else if (mano_script_state_delete_target(state) == 1) {
        mano_script_scene_entry_t *scene =
            mano_script_editor_host_selected_scene(host);

        const size_t line_index = mano_script_state_line_index(state);

        if (scene != NULL && line_index < scene->lines.count) {
            mano_script_document_line_remove(script, scene_index, line_index);

            mano_script_state_set_line_index(
                state,
                line_index < scene->lines.count
                    ? line_index
                    : (scene->lines.count > 0 ? scene->lines.count - 1U : 0U));

            mano_script_state_set_has_text_scene(state, false);
            mano_script_state_set_has_text_line(state, false);
            mano_script_editor_host_reset_column_scroll(host);
            mano_script_editor_host_save_script(host);
        }
    }
}

void mano_script_editor_host_draw_script_message(
    const mano_script_editor_host_t *host, mano_frame_t *frame,
    bool interactive) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_script_state_t *state = mano_game_script_view(game);
    mano_fade_t *modal = mano_script_state_message_modal(state);

    const char *message = mano_script_state_message(state);

    if (message[0] != '\0' && mano_fade_released(modal)) {
        mano_fade_sync(modal, true);
    }

    mano_screen_advance_fade(frame, modal);

    if (mano_fade_released(modal)) {
        mano_script_state_set_message(state, "", 0);
        return;
    }

    if (!mano_fade_visible(modal)) {
        return;
    }

    const mano_locale_t *locale = mano_locale_instance();
    const char *title = mano_locale_tr(locale, "scriptEditorTitle", 17);

    const mano_card_dialog_action_t action =
        mano_cards_draw_message_modal(frame, modal->current, interactive, title,
                                      strlen(title), message, strlen(message));

    if (action != MANO_CARD_DIALOG_ACTION_NONE) {
        mano_fade_sync(modal, false);
    }
}
