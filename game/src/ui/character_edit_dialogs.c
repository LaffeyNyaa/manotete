#include "manotete/game/ui/character_edit_dialogs.h"

#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/card_grid_drawer.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/cards_dialog.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/state.h"

#define TR(key) mano_locale_tr(mano_locale_instance(), key, sizeof(key) - 1U)

void mano_character_edit_update_dialogs(const mano_game_t *game,
                                        const mano_frame_t *frame,
                                        mano_character_state_t *view) {
    if (mano_fade_visible(&view->delete_modal)) {
        char text[MANO_GAME_MESSAGE_CAPACITY];

        if (!mano_cards_dialog_delete_confirm_text(game, text, sizeof(text))) {
            const char *fallback = TR("dialogDeleteTitle");

            mano_screen_store_text(text, sizeof(text), fallback,
                                   fallback != NULL ? strlen(fallback) : 0U);
        }

        const mano_card_dialog_action_t action = mano_cards_draw_delete_modal(
            frame, mano_fade_alpha(&view->delete_modal),
            *mano_game_delete_confirm_open(game), text, strlen(text));

        if (action == MANO_CARD_DIALOG_ACTION_CONFIRM) {
            mano_game_execute_delete(game);
            *mano_game_delete_confirm_open(game) = false;
            mano_reorder_list_reset(&view->expressions);
            view->expressions_ready = false;
        } else if (action == MANO_CARD_DIALOG_ACTION_CANCEL) {
            *mano_game_delete_confirm_open(game) = false;
        }
    }

    mano_package_flow_t *packages = mano_game_packages(game);

    if (mano_package_flow_active_modal(packages) ==
        MANO_PACKAGE_MODAL_MESSAGE) {
        char **message = mano_package_flow_message(packages);
        const char *value = message != NULL && *message != NULL ? *message : "";

        mano_screen_store_text(view->package_message_text,
                               sizeof(view->package_message_text), value,
                               strlen(value));
    }

    if (mano_fade_visible(&view->package_message_modal)) {
        const char *title = TR("dialogExportTitle");

        const mano_card_dialog_action_t action = mano_cards_draw_message_modal(
            frame, mano_fade_alpha(&view->package_message_modal),
            mano_package_flow_active_modal(packages) ==
                MANO_PACKAGE_MODAL_MESSAGE,
            title, title != NULL ? strlen(title) : 0U,
            view->package_message_text, strlen(view->package_message_text));

        if (action != MANO_CARD_DIALOG_ACTION_NONE) {
            mano_package_flow_close_modal(packages);
        }
    }

    if (mano_fade_released(&view->package_message_modal)) {
        view->package_message_text[0] = '\0';
    }
}
