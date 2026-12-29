#include "manotete/game/ui/server_rows.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/room_count.h"

static char *duplicate_text(const char *text, size_t size) {
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size > 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return copy;
}

static char *unknown_value(void) {
    const char *text =
        mano_locale_tr(mano_locale_instance(), "serverValueUnknown", 19);

    return duplicate_text(text, strlen(text));
}

static char *players_text(const mano_server_probe_status_t *status) {
    if (status == NULL || status->reach != MANO_SERVER_REACH_ONLINE) {
        return unknown_value();
    }

    return mano_format_room_count(status->players, status->capacity).text;
}

static char *latency_text(const mano_server_probe_status_t *status) {
    if (status == NULL) {
        return unknown_value();
    }

    switch (status->reach) {
    case MANO_SERVER_REACH_ONLINE:
        return mano_locale_format(mano_locale_instance(), "pingValue",
                                  (int)status->latency_ms)
            .text;

    case MANO_SERVER_REACH_INCOMPATIBLE: {
        const char *key = status->protocol_mismatch ? "netVersionMismatch"
                                                    : "netGameVersionMismatch";

        const char *text =
            mano_locale_tr(mano_locale_instance(), key, strlen(key));

        return duplicate_text(text, strlen(text));
    }

    default:
        return unknown_value();
    }
}

void mano_server_row_labels_destroy(mano_server_row_labels_t *labels) {
    if (labels == NULL) {
        return;
    }

    free(labels->name);
    free(labels->address);
    free(labels->players);
    free(labels->latency);
    memset(labels, 0, sizeof(*labels));
}

mano_text_result_t
mano_server_rows_entry_label(const mano_game_t *game, size_t index,
                             const mano_server_probe_status_t *status) {
    if (status != NULL && status->name != NULL && status->name[0] != '\0') {
        const size_t size = strlen(status->name);
        char *copy = duplicate_text(status->name, size);

        return (mano_text_result_t){
            .status = copy != NULL ? MANO_OK : MANO_ERR_ALLOC,
            .text = copy,
        };
    }

    const char *fallback = mano_server_default_name(game, index);
    const size_t size = fallback != NULL ? strlen(fallback) : 0U;
    char *copy = duplicate_text(fallback != NULL ? fallback : "", size);
    free((void *)fallback);

    return (mano_text_result_t){
        .status = copy != NULL ? MANO_OK : MANO_ERR_ALLOC,
        .text = copy,
    };
}

const mano_server_probe_status_t *mano_server_rows_probe(mano_game_t *game,
                                                         const char *address,
                                                         size_t address_size) {
    const mano_server_browser_t *browser = mano_game_server_browser(game);

    if (browser == NULL) {
        return NULL;
    }

    return mano_server_browser_status(browser, address, address_size);
}

mano_server_row_labels_t
mano_server_rows_labels(mano_game_t *game, size_t index,
                        const mano_lobby_server_t *entry) {
    const char *address = entry->address != NULL ? entry->address : "";

    const mano_server_probe_status_t *status =
        mano_server_rows_probe(game, address, strlen(address));

    const mano_text_result_t name =
        mano_server_rows_entry_label(game, index, status);

    return (mano_server_row_labels_t){
        .name = name.text,
        .address = duplicate_text(address, strlen(address)),
        .players = players_text(status),
        .latency = latency_text(status),
    };
}

size_t *mano_server_rows_order(mano_game_t *game, size_t *out_count) {
    return mano_server_display_order(mano_game_settings(game), out_count);
}

bool mano_server_rows_incompatible(mano_game_t *game, size_t index) {
    const mano_settings_t *settings = mano_game_settings(game);

    if (settings == NULL || index >= settings->lobby_servers.count) {
        return false;
    }

    const char *address = settings->lobby_servers.items[index].address;

    const mano_server_probe_status_t *status =
        mano_server_rows_probe(game, address, strlen(address));

    return status != NULL && status->reach == MANO_SERVER_REACH_INCOMPATIBLE;
}
