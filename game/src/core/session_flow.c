#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/game_state.h"
#include "manotete/game/core/lobby_form.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/server_address.h"
#include "manotete/game/net/server_browser.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/ui/play_view.h"

static void set_lobby_message(mano_lobby_state_t *form, const char *key) {
    const char *text = mano_locale_tr(mano_locale_instance(), key, strlen(key));

    mano_game_set_transient_text(form->message, sizeof(form->message), text,
                                 text == NULL ? 0U : strlen(text));
}

static void copy_setting(char *out, size_t capacity, const char *value) {
    if (capacity == 0U) {
        return;
    }

    const size_t size = strlen(value);

    if (size >= capacity) {
        memcpy(out, value, capacity - 1U);
        out[capacity - 1U] = '\0';
    } else {
        memcpy(out, value, size);
        out[size] = '\0';
    }
}

void mano_game_session_configure_voice(mano_session_config_t *config,
                                       const mano_settings_t *saved,
                                       const char *missing_tts_key,
                                       const char *missing_mt_key) {
    const char *tts_provider = mano_settings_text(saved->online_tts_provider);
    const char *tts_key_text = mano_settings_text(saved->online_tts_key);
    const char *mt_provider = mano_settings_text(saved->online_mt_provider);
    const char *mt_key_text = mano_settings_text(saved->online_mt_key);

    const mano_text_result_t tts_key =
        mano_resolve_api_key((mano_api_key_source_t){
            .provider = tts_provider,
            .provider_size = strlen(tts_provider),
            .key = tts_key_text,
            .key_size = strlen(tts_key_text),
        });

    const mano_text_result_t mt_key =
        mano_resolve_api_key((mano_api_key_source_t){
            .provider = mt_provider,
            .provider_size = strlen(mt_provider),
            .key = mt_key_text,
            .key_size = strlen(mt_key_text),
        });

    const char *tts_model = mano_settings_text(saved->online_tts_model);
    const char *mt_model = mano_settings_text(saved->online_mt_model);

    const bool tts_ready = tts_key.status == MANO_OK && tts_key.text != NULL &&
                           tts_key.text[0] != '\0' && tts_model[0] != '\0';

    const bool mt_ready = mt_key.status == MANO_OK && mt_key.text != NULL &&
                          mt_key.text[0] != '\0' && mt_model[0] != '\0';

    bool voice_synthesis;
    bool voice_translation;

    if (saved->voice_synthesis && !tts_ready) {
        mano_log_message(MANO_LOG_LEVEL_WARNING,
                         missing_tts_key != NULL
                             ? missing_tts_key
                             : "logOnlineVoiceConfigMissing");
    }

    voice_synthesis = saved->voice_synthesis && tts_ready;
    voice_translation = voice_synthesis && saved->voice_translation;

    if (voice_translation && (!saved->online_mt || !mt_ready)) {
        mano_log_message(MANO_LOG_LEVEL_WARNING,
                         missing_mt_key != NULL ? missing_mt_key
                                                : "logOnlineMtConfigMissing");
    }

    voice_translation = voice_translation && saved->online_mt && mt_ready;

    config->voice_synthesis = voice_synthesis;
    config->voice_translation = voice_translation;

    config->voice_backend =
        (voice_synthesis ? 1U : 0U) | (voice_translation ? 2U : 0U);

    free(tts_key.text);
    free(mt_key.text);
}

void mano_game_session_configure_bots(const mano_session_config_t *config,
                                      const mano_settings_t *saved) {
    const char *provider = mano_settings_text(saved->bots_provider);
    const char *key_text = mano_settings_text(saved->bots_key);

    const mano_text_result_t key = mano_resolve_api_key((mano_api_key_source_t){
        .provider = provider,
        .provider_size = strlen(provider),
        .key = key_text,
        .key_size = strlen(key_text),
    });

    copy_setting(config->bots_provider, sizeof(config->bots_provider),
                 provider);

    copy_setting(config->bots_model, sizeof(config->bots_model),
                 mano_settings_text(saved->bots_model));

    if (key.status == MANO_OK && key.text != NULL) {
        copy_setting(config->bots_key, sizeof(config->bots_key), key.text);
    }

    free(key.text);
}

void mano_game_lobby_leave(mano_game_t *game) {
    if (game == NULL) {
        return;
    }

    if (game->server_browser != NULL) {
        mano_server_browser_cancel(game->server_browser);
    }

    mano_session_t *active = mano_game_session(game);

    if (active != NULL) {
        const mano_session_context_t *ctx = mano_session_context(active);

        if (ctx != NULL && ctx->host && ctx->server != NULL) {
            // The room closes with a reason before the session is released so
            // every client learns why the host went away.
            mano_session_close_room(active, "netRoomClosed",
                                    sizeof("netRoomClosed") - 1U);
        }

        if (game->audio != NULL) {
            mano_audio_stop_voices(game->audio, active);
        }

        if (ctx != NULL && ctx->thumbnail_path != NULL &&
            ctx->thumbnail_path[0] != '\0' && game->assets != NULL) {
            mano_asset_cache_drop(game->assets, ctx->thumbnail_path,
                                  strlen(ctx->thumbnail_path));
        }
    }

    mano_game_set_session(game, NULL);

    if (active != NULL) {
        mano_session_destroy(active);
    }

    mano_game_set_active_play(game, NULL, NULL);

    mano_play_view_t **view_slot = mano_game_play_view_slot(game);

    if (view_slot != NULL && *view_slot != NULL) {
        mano_play_view_destroy(*view_slot);
        *view_slot = NULL;
    }
}

void mano_game_leave_session_screen(mano_game_t *game) {
    if (game == NULL) {
        return;
    }

    mano_game_stop_music(game);
    mano_game_lobby_leave(game);
}

void mano_game_report_session_closed(mano_game_t *game) {
    if (game == NULL) {
        return;
    }

    mano_session_t *session = mano_game_session(game);

    if (session == NULL) {
        return;
    }

    const mano_screen_t current = mano_game_current_screen(game);
    const bool session_screen = current == MANO_SCREEN_ROLE_SELECT ||
                                current == MANO_SCREEN_LOADING ||
                                current == MANO_SCREEN_PLAY_STATE;

    if (!session_screen ||
        mano_session_stage(session) != MANO_SESSION_STAGE_CLOSED ||
        mano_screen_router_transition_pending(mano_game_screens(game))) {
        return;
    }

    const mano_text_result_t failure = mano_session_error_text(session);
    const char *title =
        mano_locale_tr(mano_locale_instance(), "netDisconnected",
                       sizeof("netDisconnected") - 1U);

    if (title == NULL) {
        title = "";
    }

    const char *message = "";

    if (failure.status == MANO_OK && failure.text != NULL &&
        failure.text[0] != '\0') {
        message = failure.text;
    } else {
        const char *fallback =
            mano_locale_tr(mano_locale_instance(), "netConnectionFailed",
                           sizeof("netConnectionFailed") - 1U);

        if (fallback != NULL) {
            message = fallback;
        }
    }

    if (current == MANO_SCREEN_PLAY_STATE) {
        mano_game_stop_music(game);
    }

    mano_game_set_screen(game, MANO_SCREEN_MENU);
    mano_game_show_error(game, title, strlen(title), message, strlen(message));
    free(failure.text);
}

void mano_game_lobby_enter_new(mano_game_t *game) {
    if (game == NULL) {
        return;
    }

    if (mano_game_session(game) != NULL) {
        mano_game_lobby_leave(game);
    }

    mano_lobby_state_t *form = mano_lobby_form_state(mano_game_lobby(game));

    if (form != NULL) {
        form->map_selected = false;
        form->map_index = 0U;
        mano_game_set_transient_text(form->message, sizeof(form->message), NULL,
                                     0U);
    }

    const mano_character_list_t *characters =
        mano_store_characters(mano_game_data(game));

    if (form != NULL &&
        (characters == NULL || form->character_index >= characters->count)) {
        form->character_index = 0U;
    }

    mano_game_set_screen(game, MANO_SCREEN_NEW_GAME);
}

void mano_game_lobby_enter_join(mano_game_t *game) {
    if (game == NULL) {
        return;
    }

    if (mano_game_session(game) != NULL) {
        mano_game_lobby_leave(game);
    }

    if (game->server_browser != NULL) {
        mano_server_browser_cancel(game->server_browser);
    }

    mano_lobby_state_t *form = mano_lobby_form_state(mano_game_lobby(game));

    if (form != NULL) {
        mano_game_set_transient_text(form->message, sizeof(form->message), NULL,
                                     0U);

        const mano_character_list_t *characters =
            mano_store_characters(mano_game_data(game));

        if (characters == NULL || form->character_index >= characters->count) {
            form->character_index = 0U;
        }
    }

    mano_game_set_screen(game, MANO_SCREEN_JOIN_GAME);
}

bool mano_game_start_host(mano_game_t *game) {
    if (game == NULL) {
        return false;
    }

    mano_lobby_state_t *form = mano_lobby_form_state(mano_game_lobby(game));
    const mano_map_list_t *maps = mano_store_maps(mano_game_data(game));

    if (form == NULL || maps == NULL) {
        return false;
    }

    if (!form->map_selected || form->map_index >= maps->count) {
        set_lobby_message(form, "hintSelectMap");
        return false;
    }

    if (form->room_name[0] == '\0') {
        set_lobby_message(form, "errRoomNameEmpty");
        return false;
    }

    if (form->admin_password[0] == '\0') {
        set_lobby_message(form, "errAdminPasswordEmpty");
        return false;
    }

    if (form->port < 1 || form->port > 65535) {
        set_lobby_message(form, "errPortInvalid");
        return false;
    }

    mano_game_save_settings(game);

    const mano_settings_t *saved = mano_game_settings_const(game);
    mano_session_config_t config;
    memset(&config, 0, sizeof(config));
    config.host = true;
    config.game = game;

    config.capacity =
        form->capacity<1 ? 1 : form->capacity>(int) MANO_MAX_PLAYERS
            ? (int)MANO_MAX_PLAYERS
            : form->capacity;

    config.port = (uint16_t)form->port;
    config.map_index = form->map_index;

    const mano_map_t *map_data = &maps->items[form->map_index];

    copy_setting(config.map_id, sizeof(config.map_id),
                 map_data->id != NULL ? map_data->id : "");
    copy_setting(config.map_name, sizeof(config.map_name),
                 map_data->name != NULL ? map_data->name : "");

    config.host_roles = form->host_roles;
    config.bots = form->bots;
    copy_setting(config.room_name, sizeof(config.room_name), form->room_name);

    copy_setting(config.admin_password, sizeof(config.admin_password),
                 form->admin_password);

    mano_game_session_configure_voice(&config, saved, NULL, NULL);
    mano_game_session_configure_bots(&config, saved);

    if (mano_game_session(game) != NULL) {
        mano_game_lobby_leave(game);
    }

    mano_session_t *session = mano_session_create(&config);

    if (session == NULL) {
        set_lobby_message(form, "netConnectServerFailed");
        return false;
    }

    set_lobby_message(form, "");
    mano_game_set_session(game, session);
    mano_game_set_play_view(game, NULL);
    mano_game_set_screen(game, MANO_SCREEN_LOADING);
    return true;
}

bool mano_game_start_join(mano_game_t *game) {
    if (game == NULL) {
        return false;
    }

    mano_lobby_state_t *form = mano_lobby_form_state(mano_game_lobby(game));

    if (form == NULL) {
        return false;
    }

    char host[MANO_SERVER_ADDRESS_CAPACITY];
    uint16_t port = 0U;

    if (!mano_server_address_parse(form->join_address,
                                   strlen(form->join_address), host,
                                   sizeof(host), &port)) {
        set_lobby_message(form, "netConnectServerFailed");
        return false;
    }

    if (game->server_browser != NULL) {
        mano_server_browser_cancel(game->server_browser);
    }

    mano_session_config_t config;
    memset(&config, 0, sizeof(config));
    config.host = false;
    config.game = game;
    config.join_port = port;
    copy_setting(config.join_host, sizeof(config.join_host), host);

    if (mano_game_session(game) != NULL) {
        mano_game_lobby_leave(game);
    }

    mano_session_t *session = mano_session_create(&config);

    if (session == NULL) {
        set_lobby_message(form, "netConnectServerFailed");
        return false;
    }

    set_lobby_message(form, "");
    mano_game_set_session(game, session);
    return true;
}
