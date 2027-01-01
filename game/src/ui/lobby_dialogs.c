#include "manotete/game/ui/lobby_dialogs.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/form_row.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/server_address_dialog.h"
#include "manotete/game/ui/server_list_page.h"

#define MANO_SERVER_ADD_DIALOG_WIDTH 460.0F
#define MANO_SERVER_ADD_FIELD_GAP 10.0F
#define MANO_SERVER_ADD_ERROR_HEIGHT 22.0F
#define MANO_SERVER_ADD_FOOTER_GAP 16.0F

static float address_dialog_height(void) {
    return MANO_FORM_DIALOG_CONTENT_TOP + MANO_FORM_ROW_GAP + MANO_ROW_HEIGHT +
           MANO_SERVER_ADD_FIELD_GAP + MANO_SERVER_ADD_ERROR_HEIGHT +
           MANO_SERVER_ADD_FOOTER_GAP + MANO_THEME_MODAL_FOOTER_HEIGHT +
           MANO_FORM_DIALOG_PADDING + MANO_THEME_STROKE;
}

void mano_lobby_host_draw_server_add_dialog(const mano_lobby_host_t *host,
                                            const mano_frame_t *frame,
                                            float opacity, bool interactive) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_join_state_t *view = mano_game_join_view(game);
    const float height = address_dialog_height();

    const char *title =
        mano_locale_tr(mano_locale_instance(), "serverAddTitle", 14);

    const mano_dialog_shape_t shape = {
        .width = MANO_SERVER_ADD_DIALOG_WIDTH,
        .height = height,
        .margin = MANO_MODAL_MARGIN,
    };

    mano_dialog_window_t *shell =
        mano_dialog_window_create(frame, shape, title, strlen(title), opacity,
                                  interactive && opacity >= 1.0F);

    if (shell == NULL) {
        return;
    }

    const float alpha = mano_dialog_window_alpha(shell);
    const mano_rect_t content = mano_dialog_window_content(shell);
    const bool ready = mano_dialog_window_ready(shell);

    const char *label =
        mano_locale_tr(mano_locale_instance(), "labelAddress", 12);

    const mano_form_field_row_t field = {
        .area = content,
        .top = content.y + MANO_FORM_ROW_GAP,
        .share = {.value = 0.32F},
        .label = label,
        .label_size = strlen(label),
        .opacity = alpha,
        .caption_shift = MANO_SCREEN_FIELD_CAPTION_SHIFT,
    };

    const mano_row_boxes_t row = mano_form_field_row_begin(frame, &field);

    const mano_widget_id_t address_id = mano_widget_key(
        "server-add-address", sizeof("server-add-address") - 1U);

    if (view->add_focus && ready) {
        mano_focus_state_set_focus_id(mano_frame_focus(frame), address_id);
        view->add_focus = false;
    }

    const mano_text_input_result_t typed = mano_screen_text_field(
        frame, address_id, row.control, &view->add_address, 63U, alpha,
        MANO_TEXT_CHARSET_ANY);

    if (typed.changed) {
        free(view->add_error);
        view->add_error = NULL;
    }

    mano_server_address_dialog_draw_add_error(
        frame, view,
        (mano_rect_t){.x = content.x,
                      .y = row.control.y + row.control.h +
                           MANO_SERVER_ADD_FIELD_GAP,
                      .w = content.w,
                      .h = MANO_SERVER_ADD_ERROR_HEIGHT},
        alpha);

    const mano_rect_t footer = mano_dialog_window_footer_box(shell);

    const char *confirm_label =
        mano_locale_tr(mano_locale_instance(), "commonAdd", 9);
    const char *cancel_label =
        mano_locale_tr(mano_locale_instance(), "commonCancel", 12);

    const mano_dialog_labels_t dialog_labels = {
        .confirm = confirm_label,
        .confirm_size = strlen(confirm_label),
        .cancel = cancel_label,
        .cancel_size = strlen(cancel_label),
    };

    const mano_dialog_look_t look = {
        .confirm_primary = true,
        .confirm_enabled = true,
        .opacity = alpha,
    };

    mano_dialog_action_t action = mano_form_dialog_footer(
        frame, footer, dialog_labels, look,
        mano_widget_key("server-add-confirm",
                        sizeof("server-add-confirm") - 1U),
        mano_widget_key("server-add-cancel", sizeof("server-add-cancel") - 1U));

    if (ready) {
        if (typed.submitted) {
            action = MANO_DIALOG_ACTION_CONFIRM;
        }

        if (mano_screen_consume_escape(frame)) {
            action = MANO_DIALOG_ACTION_CANCEL;
        }
    }

    mano_dialog_window_destroy(shell);

    if (!ready) {
        return;
    }

    if (action == MANO_DIALOG_ACTION_CANCEL) {
        mano_fade_sync(&view->add_modal, false);
    } else if (action == MANO_DIALOG_ACTION_CONFIRM) {
        mano_server_address_dialog_submit_address(game, view);
    }
}

void mano_lobby_host_draw_server_delete_dialog(const mano_lobby_host_t *host,
                                               const mano_frame_t *frame,
                                               float opacity,
                                               bool interactive) {
    mano_game_t *game = mano_lobby_host_owner(host);
    mano_join_state_t *view = mano_game_join_view(game);
    const char *text = view->delete_text != NULL ? view->delete_text : "";

    const mano_card_dialog_action_t action = mano_cards_draw_delete_modal(
        frame, opacity, interactive, text, strlen(text));

    if (action == MANO_CARD_DIALOG_ACTION_NONE) {
        return;
    }

    mano_fade_sync(&view->delete_modal, false);

    if (action == MANO_CARD_DIALOG_ACTION_CONFIRM) {
        const size_t count = mano_game_settings(game)->lobby_servers.count;

        mano_server_list_page_remove_server(game, view->delete_index);

        if (count == 0U) {
            view->selected = 0U;
        } else if (view->selected >= count - 1U) {
            view->selected = count - 1U;
        }
    }
}
