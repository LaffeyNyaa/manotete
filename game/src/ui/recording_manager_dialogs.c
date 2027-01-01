#include "manotete/game/ui/recording_manager_dialogs.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/menu_backdrop.h"
#include "manotete/game/core/recording_flow.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/modal_metrics.h"
#include "manotete/game/ui/recording_manager_shared.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state_join.h"

static char *mano_recording_trim_space(const char *text, size_t *out_size) {
    size_t begin = 0U;

    while (begin < *out_size && (text[begin] == ' ' || text[begin] == '\t' ||
                                 text[begin] == '\r' || text[begin] == '\n')) {
        ++begin;
    }

    if (begin == *out_size) {
        *out_size = 0U;
        return NULL;
    }

    size_t end = *out_size;

    while (end > begin && (text[end - 1U] == ' ' || text[end - 1U] == '\t' ||
                           text[end - 1U] == '\r' || text[end - 1U] == '\n')) {
        --end;
    }

    *out_size = end - begin;
    char *copy = malloc(*out_size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, text + begin, *out_size);
    copy[*out_size] = '\0';
    return copy;
}

static mano_text_buffer_t *mano_recording_name_field(void) {
    static mano_text_buffer_t *field = NULL;

    if (field == NULL) {
        field = calloc(1U, sizeof(*field));
    }

    return field;
}

void mano_lobby_host_draw_rename_dialog(const mano_lobby_host_t *host,
                                        const mano_frame_t *frame,
                                        mano_recording_manager_state_t *state) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_fade_sync(&state->rename_modal, state->rename_open);

    const float alpha = mano_fade_alpha(&state->rename_modal);

    const bool ready = !mano_focus_state_blocked(mano_frame_focus(frame)) &&
                       state->rename_open &&
                       state->rename_modal.current >= 1.0F;

    const float height = MANO_FORM_DIALOG_CONTENT_TOP + MANO_FORM_ROW_GAP +
                         MANO_ROW_HEIGHT + MANO_RECORDING_DIALOG_FOOTER_GAP +
                         MANO_THEME_MODAL_FOOTER_HEIGHT +
                         MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;

    const char *title =
        mano_locale_tr(mano_locale_instance(), "recordingRenameTitle",
                       sizeof("recordingRenameTitle") - 1U);

    mano_dialog_window_t *shell = mano_dialog_window_create(
        frame,
        (mano_dialog_shape_t){.width = MANO_RECORDING_DIALOG_WIDTH,
                              .height = height,
                              .margin = MANO_MODAL_MARGIN},
        title, title == NULL ? 0U : strlen(title), alpha, ready);

    if (shell == NULL) {
        return;
    }

    const mano_rect_t content = mano_dialog_window_content(shell);

    const mano_rect_t field_box = {
        .x = content.x,
        .y = content.y + MANO_FORM_ROW_GAP,
        .w = content.w,
        .h = MANO_ROW_HEIGHT,
    };

    const mano_widget_id_t field_id = mano_widget_key(
        "recording-rename-input", sizeof("recording-rename-input") - 1U);

    mano_text_buffer_t *field = mano_recording_name_field();

    if (field == NULL) {
        mano_dialog_window_destroy(shell);
        return;
    }

    if (state->name_focus && ready) {
        mano_focus_state_set_focus_id(mano_frame_focus(frame), field_id);
        state->name_focus = false;
        mano_text_buffer_assign(field, state->name, strlen(state->name));
    }

    const mano_text_input_result_t input = mano_screen_text_field(
        frame, field_id, field_box, field, MANO_RECORDING_NAME_CAPACITY - 1U,
        alpha, MANO_TEXT_CHARSET_ANY);

    if (input.changed) {
        mano_screen_store_text(state->name, sizeof(state->name), field->data,
                               field->size);
    }

    size_t name_size = strlen(state->name);
    char *name = mano_recording_trim_space(state->name, &name_size);
    const bool name_ok = name != NULL && name_size > 0U;

    const char *ok_label = mano_locale_tr(mano_locale_instance(), "commonOk",
                                          sizeof("commonOk") - 1U);

    const char *cancel_label = mano_locale_tr(
        mano_locale_instance(), "commonCancel", sizeof("commonCancel") - 1U);

    const mano_dialog_action_t action = mano_form_dialog_footer(
        frame, mano_dialog_window_footer_box(shell),
        (mano_dialog_labels_t){
            .confirm = ok_label,
            .confirm_size = ok_label == NULL ? 0U : strlen(ok_label),
            .cancel = cancel_label,
            .cancel_size = cancel_label == NULL ? 0U : strlen(cancel_label),
        },
        (mano_dialog_look_t){.confirm_primary = true,
                             .confirm_enabled = name_ok,
                             .opacity = alpha},
        mano_widget_key("recording-rename-confirm",
                        sizeof("recording-rename-confirm") - 1U),
        mano_widget_key("recording-rename-cancel",
                        sizeof("recording-rename-cancel") - 1U));

    if (ready) {
        const mano_dialog_action_t resolved =
            input.submitted && name_ok ? MANO_DIALOG_ACTION_CONFIRM : action;

        if (mano_form_dialog_cancelled(frame,
                                       resolved == MANO_DIALOG_ACTION_CANCEL)) {
            state->rename_open = false;
            mano_fade_sync(&state->rename_modal, false);
            mano_focus_state_set_focus_id(mano_frame_focus(frame), 0U);
        } else if (resolved == MANO_DIALOG_ACTION_CONFIRM) {
            const mano_recording_flow_t *flow = mano_game_recordings(game);

            mano_library_t *library =
                flow == NULL ? NULL : mano_recording_flow_library(flow);

            const mano_recording_info_list_t *entries =
                library == NULL ? NULL : mano_library_entries(library);

            if (library != NULL && entries != NULL &&
                state->selected < entries->count && name_ok) {
                mano_library_rename(library, state->selected, name, name_size);
                state->pending_action = MANO_RECORDING_MANAGER_ACTION_RENAME;
            }

            state->rename_open = false;
            mano_fade_sync(&state->rename_modal, false);
        }
    }

    free(name);
    mano_dialog_window_destroy(shell);
}

void mano_lobby_host_draw_delete_dialog(const mano_lobby_host_t *host,
                                        const mano_frame_t *frame,
                                        mano_recording_manager_state_t *state) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_fade_sync(&state->delete_modal, state->delete_open);

    const float alpha = mano_fade_alpha(&state->delete_modal);

    const bool ready = !mano_focus_state_blocked(mano_frame_focus(frame)) &&
                       state->delete_open &&
                       state->delete_modal.current >= 1.0F;

    const mano_recording_flow_t *flow = mano_game_recordings(game);

    mano_library_t *library =
        flow == NULL ? NULL : mano_recording_flow_library(flow);

    const mano_recording_info_list_t *entries =
        library == NULL ? NULL : mano_library_entries(library);

    const bool selected = entries != NULL && state->selected < entries->count;
    const char *name = selected ? entries->items[state->selected].name : NULL;

    const mano_text_result_t body =
        selected && name != NULL
            ? mano_locale_format(mano_locale_instance(), "recordingDeleteBody",
                                 name)
            : (mano_text_result_t){.status = MANO_OK, .text = NULL};

    const char *body_text = body.text == NULL ? "" : body.text;

    const mano_card_dialog_action_t action = mano_cards_draw_delete_modal(
        frame, alpha, ready, body_text, strlen(body_text));

    if (action == MANO_CARD_DIALOG_ACTION_CONFIRM) {
        if (library != NULL && selected) {
            mano_library_remove(library, state->selected);
            state->pending_action = MANO_RECORDING_MANAGER_ACTION_DELETE;
        }

        mano_menu_backdrop_sync_library(mano_game_backdrop(game));
        state->delete_open = false;
        mano_fade_sync(&state->delete_modal, false);
    } else if (action == MANO_CARD_DIALOG_ACTION_CANCEL) {
        state->delete_open = false;
        mano_fade_sync(&state->delete_modal, false);
    }

    free(body.text);
}
