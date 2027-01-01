#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_state.h"
#include "manotete/game/core/headless.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/session.h"

struct mano_headless_server {
    mano_game_t *game;
    bool ready_logged;
    bool failed;
};

static bool find_map(const mano_game_t *game, const char *query,
                     size_t query_size, size_t *out_index) {
    const mano_map_list_t *maps = mano_store_maps(mano_game_data(game));
    char *folded;
    size_t index;
    size_t named_count = 0U;
    size_t named_last = 0U;
    bool found = false;

    if (maps == NULL || query == NULL || out_index == NULL) {
        return false;
    }

    folded = mano_name_folded(query, query_size).text;

    if (folded == NULL) {
        return false;
    }

    for (index = 0U; index < maps->count; ++index) {
        mano_text_result_t candidate = mano_name_folded(
            maps->items[index].name, maps->items[index].name == NULL
                                         ? 0U
                                         : strlen(maps->items[index].name));

        if (candidate.status == MANO_OK && candidate.text != NULL &&
            strcmp(candidate.text, folded) == 0) {
            ++named_count;
            named_last = index;
        }

        free(candidate.text);
    }

    if (named_count == 1U) {
        free(folded);
        *out_index = named_last;
        return true;
    }

    if (named_count > 1U) {
        size_t chosen = named_last;
        bool id_matched = false;

        for (index = 0U; index < maps->count; ++index) {
            const char *id = maps->items[index].id;
            mano_text_result_t candidate;

            if (id == NULL) {
                continue;
            }

            candidate = mano_name_folded(id, strlen(id));

            if (candidate.status != MANO_OK || candidate.text == NULL) {
                continue;
            }

            if (strcmp(candidate.text, folded) == 0) {
                chosen = index;
                id_matched = true;
                free(candidate.text);
                break;
            }

            if (!id_matched && strcmp(id, maps->items[chosen].id) < 0) {
                chosen = index;
            }

            free(candidate.text);
        }

        mano_log_message_args(
            MANO_LOG_LEVEL_WARNING, "cliMapAmbiguous", query,
            maps->items[chosen].id == NULL ? "" : maps->items[chosen].id);

        free(folded);
        *out_index = chosen;
        return true;
    }

    for (index = 0U; index < maps->count; ++index) {
        if (maps->items[index].id != NULL &&
            strlen(maps->items[index].id) == query_size &&
            memcmp(maps->items[index].id, query, query_size) == 0) {
            *out_index = index;
            found = true;
            break;
        }
    }

    free(folded);
    return found;
}

mano_headless_server_t *mano_headless_server_create(void) {
    mano_headless_server_t *server = calloc(1U, sizeof(*server));

    if (server == NULL) {
        return NULL;
    }

    server->game = mano_game_create();

    if (server->game == NULL) {
        free(server);
        return NULL;
    }

    return server;
}

void mano_headless_server_destroy(mano_headless_server_t *server) {
    if (server == NULL) {
        return;
    }

    mano_game_destroy(server->game);
    free(server);
}

bool mano_headless_server_open(mano_headless_server_t *server,
                               const char *map_query, size_t map_query_size) {
    const mano_map_list_t *maps;
    const mano_lobby_state_t *lobby;
    const mano_settings_t *saved;
    const mano_map_t *map_data;
    size_t map_index;
    mano_session_config_t config;
    mano_session_t *session;

    if (server == NULL || server->game == NULL) {
        return false;
    }

    mano_game_load_user_data(server->game);
    saved = mano_game_settings_const(server->game);

    if (!find_map(server->game, map_query, map_query_size, &map_index)) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "cliMapMissing",
                              map_query == NULL ? "" : map_query);

        return false;
    }

    maps = mano_store_maps(mano_game_data(server->game));
    map_data = &maps->items[map_index];

    if (map_data->scenes.count == 0U) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "cliMapNoScenes",
                              map_data->name == NULL ? "" : map_data->name);

        return false;
    }

    if (saved->lobby_port < 1 || saved->lobby_port > 65535) {
        mano_log_message(MANO_LOG_LEVEL_ERROR, "errPortInvalid");
        return false;
    }

    if (saved->lobby_room_name == NULL || saved->lobby_room_name[0] == '\0') {
        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "cliRoomNameFallback",
                              map_data->name == NULL ? "" : map_data->name);
    }

    mano_lobby_form_fill_room(mano_game_lobby(server->game),
                              mano_game_data(server->game), map_index, saved);

    lobby = mano_lobby_form_state_const(mano_game_lobby(server->game));

    memset(&config, 0, sizeof(config));
    config.host = true;
    config.serve_only = true;
    config.capacity = lobby->capacity;
    config.admin_password[0] = '\0';
    config.port = (uint16_t)lobby->port;
    config.map_index = lobby->map_index;

    const char *map_id_text = map_data->id != NULL ? map_data->id : "";
    const char *map_name_text = map_data->name != NULL ? map_data->name : "";

    memcpy(config.map_id, map_id_text,
           mano_text_length(map_id_text, sizeof(config.map_id) - 1U));
    memcpy(config.map_name, map_name_text,
           mano_text_length(map_name_text, sizeof(config.map_name) - 1U));

    config.host_roles = lobby->host_roles;
    config.bots = lobby->bots;

    memcpy(config.room_name, lobby->room_name, sizeof(config.room_name) - 1U);

    memcpy(config.admin_password, lobby->admin_password,
           sizeof(config.admin_password) - 1U);

    mano_game_session_configure_bots(&config, saved);

    mano_game_session_configure_voice(&config, saved, "cliVoiceNoInference",
                                      "cliTranslationNoInference");

    session = mano_session_create(&config);

    if (session == NULL) {
        mano_log_message(MANO_LOG_LEVEL_ERROR, "logUnexpectedError");
        return false;
    }

    mano_game_set_session(server->game, session);
    return true;
}

mano_status_t mano_headless_server_tick(mano_headless_server_t *server) {
    mano_session_t *session;
    mano_session_context_t *context;
    SDL_Event event;

    if (server == NULL || server->game == NULL) {
        return MANO_ERR_INVALID;
    }

    session = mano_game_session(server->game);

    if (session == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_session_update(session);
    context = mano_session_context(session);

    if (!server->ready_logged && context != NULL &&
        context->stage == MANO_SESSION_STAGE_SERVING) {
        const mano_play_room_t *room = mano_session_room_const(session);

        server->ready_logged = true;

        mano_log_message_args(MANO_LOG_LEVEL_INFO, "cliServerReady",
                              room == NULL ? "" : room->room_name,
                              room == NULL ? "" : room->map_name,
                              (unsigned long long)context->listen_port);
    }

    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            mano_game_set_session(server->game, NULL);
            mano_session_destroy(session);
            return MANO_ERR_INVALID;
        }
    }

    if (context != NULL && context->stage == MANO_SESSION_STAGE_CLOSED) {
        server->failed = context->error != NULL && context->error[0] != '\0';
        mano_game_set_session(server->game, NULL);
        mano_session_destroy(session);
        return MANO_ERR_INVALID;
    }

    return MANO_OK;
}

bool mano_headless_server_failed(const mano_headless_server_t *server) {
    return server != NULL && server->failed;
}
