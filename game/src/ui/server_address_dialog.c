#include "manotete/game/ui/server_address_dialog.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/core/settings_types.h"
#include "manotete/game/net/server_address.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/screen.h"

static bool set_owned_text(char **slot, const char *text, size_t size) {
    if (size == SIZE_MAX) {
        size = text != NULL ? strlen(text) : 0U;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return false;
    }

    if (size > 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    free(*slot);
    *slot = copy;
    return true;
}

void mano_server_address_dialog_draw_add_error(mano_frame_t *frame,
                                               const mano_join_state_t *view,
                                               mano_rect_t box, float opacity) {
    const char *error = view->add_error != NULL ? view->add_error : "";
    const bool has_error = error[0] != '\0';

    const char *text = has_error ? error
                                 : mano_locale_tr(mano_locale_instance(),
                                                  "serverAddressHint", 18);

    const mano_color_t tint =
        has_error ? mano_theme_error : mano_theme_secondary;

    mano_screen_label_elided(
        frame, box, text, strlen(text), MANO_THEME_SMALL_SIZE,
        mano_color_scaled_alpha(tint, opacity), MANO_TEXT_ALIGN_LEFT);
}

mano_server_edit_t
mano_server_address_dialog_submit_address(mano_game_t *game,
                                          mano_join_state_t *view) {
    const char *address =
        view->add_address.data != NULL ? view->add_address.data : "";

    const mano_text_result_t canonical =
        mano_server_address_canonical(address, strlen(address));

    if (canonical.status != MANO_OK || canonical.text == NULL ||
        canonical.text[0] == '\0') {
        free(canonical.text);

        set_owned_text(
            &view->add_error,
            mano_locale_tr(mano_locale_instance(), "serverAddressInvalid", 21),
            SIZE_MAX);

        return MANO_SERVER_EDIT_INVALID;
    }

    mano_settings_t *settings = mano_game_settings(game);

    if (settings == NULL) {
        free(canonical.text);
        return MANO_SERVER_EDIT_INVALID;
    }

    for (size_t index = 0U; index < settings->lobby_servers.count; ++index) {
        const char *existing = settings->lobby_servers.items[index].address;

        if (existing != NULL && strcmp(existing, canonical.text) == 0) {
            free(canonical.text);

            set_owned_text(
                &view->add_error,
                mano_locale_tr(mano_locale_instance(), "serverDuplicate", 16),
                SIZE_MAX);

            return MANO_SERVER_EDIT_DUPLICATE;
        }
    }

    if (settings->lobby_servers.count >= MANO_MAX_SAVED_SERVERS) {
        free(canonical.text);

        set_owned_text(
            &view->add_error,
            mano_locale_tr(mano_locale_instance(), "serverLimitReached", 19),
            SIZE_MAX);

        return MANO_SERVER_EDIT_FULL;
    }

    if (settings->lobby_servers.count == settings->lobby_servers.capacity) {
        const size_t capacity = settings->lobby_servers.capacity == 0U
                                    ? 4U
                                    : settings->lobby_servers.capacity * 2U;

        mano_lobby_server_t *grown =
            realloc(settings->lobby_servers.items, capacity * sizeof(*grown));

        if (grown == NULL) {
            free(canonical.text);
            return MANO_SERVER_EDIT_INVALID;
        }

        settings->lobby_servers.items = grown;
        settings->lobby_servers.capacity = capacity;
    }

    const size_t size = strlen(canonical.text);
    char *stored = malloc(size + 1U);

    if (stored == NULL) {
        free(canonical.text);
        return MANO_SERVER_EDIT_INVALID;
    }

    memcpy(stored, canonical.text, size);
    stored[size] = '\0';

    settings->lobby_servers.items[settings->lobby_servers.count++] =
        (mano_lobby_server_t){.address = stored, .name = NULL};

    free(canonical.text);

    view->selected = settings->lobby_servers.count - 1U;
    set_owned_text(&view->add_error, "", 0U);
    free(view->add_address.data);
    view->add_address.data = NULL;
    view->add_address.size = 0U;
    view->add_address.capacity = 0U;
    mano_fade_sync(&view->add_modal, false);
    mano_game_save_settings(game);

    const size_t count = settings->lobby_servers.count;
    const char **addresses = calloc(count, sizeof(*addresses));
    mano_server_browser_t *browser = mano_game_server_browser(game);

    if (addresses != NULL && browser != NULL) {
        for (size_t index = 0U; index < count; ++index) {
            addresses[index] = settings->lobby_servers.items[index].address;
        }

        mano_server_browser_refresh(browser, addresses, count);
    }

    free(addresses);
    return MANO_SERVER_EDIT_OK;
}
