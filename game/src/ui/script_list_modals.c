#include "manotete/game/ui/script_list_modals.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_name_dialog.h"

void mano_script_list_modals_request_create(const mano_script_state_t *state) {
    mano_script_state_set_create_name(state, "", 0);
    mano_script_state_set_create_map_index(state, 0);
    mano_script_state_set_create_map_open(state, false);
    mano_script_state_set_create_error(state, "", 0);
    mano_script_state_set_create_focus(state, true);
    mano_fade_sync(mano_script_state_create_modal(state), true);
}

void mano_script_editor_host_draw_create(const mano_script_editor_host_t *host,
                                         const mano_frame_t *frame,
                                         const mano_script_state_t *state,
                                         float opacity, bool interactive) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    const mano_map_list_t *maps = mano_store_maps(mano_game_data(game));
    const char *create_error = mano_script_state_create_error(state);
    const bool has_maps = maps != NULL && maps->count > 0;

    const char *error = NULL;

    if (!has_maps) {
        const char *key = "hintCreateMapFirst";
        error = mano_locale_tr(mano_locale_instance(), key, strlen(key));
    } else if (create_error[0] != '\0') {
        error = create_error;
    }

    const float alpha = mano_modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0F;

    const mano_script_name_dialog_options_t options = {
        error != NULL && error[0] != '\0',
        true,
    };

    const float height = mano_script_name_dialog_height(options);

    const char *title =
        mano_locale_tr(mano_locale_instance(), "scriptCreateTitle", 17);

    const mano_dialog_shape_t shape = {
        MANO_SCRIPT_DIALOG_WIDTH,
        height,
        MANO_MODAL_MARGIN,
    };

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame, shape, title, strlen(title), alpha, ready);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t content = mano_dialog_window_content(shell);
    mano_text_input_result_t name_result = {false, false, false};
    float error_top = 0.0F;

    mano_script_name_dialog_draw_rows(game, frame, state, content, alpha, ready,
                                      &name_result, &error_top);

    mano_script_name_dialog_draw_name_error(frame, error, content.x, error_top,
                                            content.w, alpha);

    const char *ok_label =
        mano_locale_tr(mano_locale_instance(), "commonOk", 8);

    const char *cancel_label =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const mano_dialog_labels_t labels = {
        ok_label,
        strlen(ok_label),
        cancel_label,
        strlen(cancel_label),
    };

    const mano_dialog_look_t look = {true, false, has_maps, alpha};

    const mano_dialog_action_t action = mano_form_dialog_footer(
        frame, mano_dialog_window_footer_box(shell), labels, look,
        mano_widget_key("map-dialog-confirm",
                        sizeof("map-dialog-confirm") - 1U),
        mano_widget_key("map-dialog-cancel", sizeof("map-dialog-cancel") - 1U));

    mano_script_name_dialog_apply_create_result(
        frame, game, state, action, ready, name_result.submitted, has_maps);

    mano_dialog_window_destroy(shell);
}

void mano_script_editor_host_draw_delete(const mano_script_editor_host_t *host,
                                         const mano_frame_t *frame,
                                         const mano_script_state_t *state,
                                         bool interactive) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_fade_t *modal = mano_script_state_delete_modal(state);
    mano_screen_advance_fade(frame, modal);

    if (!mano_fade_visible(modal)) {
        return;
    }

    const mano_locale_t *locale = mano_locale_instance();
    const char *title = mano_locale_tr(locale, "scriptDeleteTitle", 17);
    const char *body = mano_locale_tr(locale, "scriptDeleteConfirm", 19);
    const char *confirm = mano_locale_tr(locale, "commonDelete", 12);

    const mano_card_dialog_action_t action = mano_cards_draw_package_modal(
        frame, modal->current, interactive, title, strlen(title), body,
        strlen(body), confirm, strlen(confirm), true, true);

    if (action == MANO_CARD_DIALOG_ACTION_NONE) {
        return;
    }

    mano_fade_sync(modal, false);

    if (action != MANO_CARD_DIALOG_ACTION_CONFIRM) {
        return;
    }

    mano_store_t *data = mano_game_data(game);
    const mano_script_list_t *scripts = mano_store_scripts(data);
    size_t index = mano_game_script_editor(game)->script_index;

    if (scripts != NULL && index < scripts->count) {
        (void)mano_store_script_delete(data, index);
        const size_t count = mano_store_scripts(data)->count;

        mano_game_script_editor(game)->script_index =
            count == 0 ? 0 : (index < count ? index : count - 1U);
    }
}

void mano_script_editor_host_request_rename(
    const mano_script_editor_host_t *host, const mano_script_state_t *state) {
    mano_game_t *game = mano_script_editor_host_owner(host);
    const size_t index = mano_game_script_editor(game)->script_index;

    const mano_script_list_t *scripts =
        mano_store_scripts(mano_game_data(game));

    if (scripts == NULL || index >= scripts->count) {
        return;
    }

    mano_script_state_set_rename_index(state, index);
    mano_script_state_set_rename_error(state, "", 0);
    mano_script_state_set_rename_focus(state, true);
    const char *name = scripts->items[index].name;

    mano_script_state_set_rename_name(state, name,
                                      name != NULL ? strlen(name) : 0);

    mano_fade_sync(mano_script_state_rename_modal(state), true);
}

void mano_script_editor_host_draw_rename(const mano_script_editor_host_t *host,
                                         const mano_frame_t *frame,
                                         const mano_script_state_t *state,
                                         float opacity, bool interactive) {
    const float alpha = mano_modal_alpha(opacity);
    const bool ready = interactive && alpha >= 1.0F;
    const char *error = mano_script_state_rename_error(state);

    const mano_script_name_dialog_options_t options = {
        error[0] != '\0',
        false,
    };

    const float height = mano_script_name_dialog_height(options);

    const char *title =
        mano_locale_tr(mano_locale_instance(), "scriptRenameTitle", 17);

    const mano_dialog_shape_t shape = {
        MANO_SCRIPT_DIALOG_WIDTH,
        height,
        MANO_MODAL_MARGIN,
    };

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame, shape, title, strlen(title), alpha, ready);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t content = mano_dialog_window_content(shell);
    const mano_row_share_t share = {0.0F};

    const char *label =
        mano_locale_tr(mano_locale_instance(), "scriptNameLabel", 15);

    const mano_form_field_row_t name_spec = {
        .area = content,
        .top = content.y + MANO_FORM_ROW_GAP,
        .share = share,
        .label = label,
        .label_size = strlen(label),
        .opacity = alpha,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t name_row =
        mano_form_field_row_begin(frame, &name_spec);

    const mano_widget_id_t name_id = mano_widget_key(
        "script-rename-input", sizeof("script-rename-input") - 1U);

    if (mano_script_state_rename_focus(state) && ready) {
        mano_focus_state_set_focus_id(mano_frame_focus(frame), name_id);
        mano_script_state_set_rename_focus(state, false);
    }

    char *buffer = malloc(MANO_SCRIPT_STATE_TEXT_CAPACITY);
    mano_text_input_result_t result = {false, false, false};

    if (buffer != NULL) {
        const char *stored = mano_script_state_rename_name(state);
        const size_t stored_size = strlen(stored);
        memcpy(buffer, stored, stored_size + 1U);

        mano_text_buffer_t text = {
            buffer,
            stored_size,
            MANO_SCRIPT_STATE_TEXT_CAPACITY,
        };

        result = mano_screen_text_field(frame, name_id, name_row.control, &text,
                                        MANO_SCRIPT_STATE_TEXT_CAPACITY - 1U,
                                        alpha, MANO_TEXT_CHARSET_ANY);

        mano_script_state_set_rename_name(state, text.data, text.size);
        free(text.data);
    }

    if (result.changed) {
        mano_script_state_set_rename_error(state, "", 0);
    }

    mano_script_name_dialog_draw_name_error(
        frame, error, content.x,
        name_row.control.y + name_row.control.h + MANO_SCRIPT_DIALOG_FIELD_GAP,
        content.w, alpha);

    const char *ok_label =
        mano_locale_tr(mano_locale_instance(), "commonOk", 8);

    const char *cancel_label =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const mano_dialog_labels_t labels = {
        ok_label,
        strlen(ok_label),
        cancel_label,
        strlen(cancel_label),
    };

    const mano_dialog_look_t look = {true, false, true, alpha};

    mano_dialog_action_t action = mano_form_dialog_footer(
        frame, mano_dialog_window_footer_box(shell), labels, look,
        mano_widget_key("script-dialog-confirm",
                        sizeof("script-dialog-confirm") - 1U),
        mano_widget_key("script-dialog-cancel",
                        sizeof("script-dialog-cancel") - 1U));

    if (ready) {
        if (result.submitted) {
            action = MANO_DIALOG_ACTION_CONFIRM;
        }

        if (mano_screen_consume_escape(frame)) {
            action = MANO_DIALOG_ACTION_CANCEL;
        }

        if (action == MANO_DIALOG_ACTION_CANCEL) {
            mano_fade_sync(mano_script_state_rename_modal(state), false);
        } else if (action == MANO_DIALOG_ACTION_CONFIRM) {
            mano_script_name_dialog_confirm_rename(
                mano_script_editor_host_owner(host), state);
        }
    }

    mano_dialog_window_destroy(shell);
}
