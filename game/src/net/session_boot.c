#include "manotete/game/net/session_boot.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/session_private.h"
#include "manotete/game/net/session_resources.h"
#include "manotete/game/net/session_voice.h"

static void boot_fail(mano_session_t *session, const char *key,
                      size_t key_size) {
    mano_session_private_fail(session, key, key_size);
}

static void boot_disable_voice(mano_session_context_t *ctx) {
    if (ctx->room != NULL) {
        ctx->room->voice_synthesis = false;
        ctx->room->voice_translation = false;
    }
}

static char *boot_dup_text(const char *text) {
    if (text == NULL) {
        return NULL;
    }

    return mano_net_str_dup(text, strlen(text));
}

static void boot_free_online(mano_asset_voice_online_config_t *online) {
    free(online->tts_provider);
    free(online->tts_key);
    free(online->tts_model);
    free(online->mt_provider);
    free(online->mt_key);
    free(online->mt_model);
    memset(online, 0, sizeof(*online));
}

/// Starts the voice runtime when the room synthesizes speech. A runtime that
/// cannot start turns voice synthesis off for the room instead of failing it.
static void boot_start_voice(mano_session_context_t *ctx) {
    if (ctx->room == NULL || !ctx->room->voice_synthesis ||
        ctx->voice != NULL) {
        return;
    }

    if (ctx->game == NULL) {
        boot_disable_voice(ctx);
        return;
    }

    const mano_game_t *game = (const mano_game_t *)ctx->game;
    const mano_settings_t *saved = mano_game_settings_const(game);

    ctx->voice_started = mano_net_ticks();

    mano_asset_voice_t *voice = mano_asset_voice_create();

    if (voice == NULL) {
        boot_disable_voice(ctx);
        return;
    }

    const char *tts_provider = mano_settings_text(saved->online_tts_provider);
    const char *tts_key_text = mano_settings_text(saved->online_tts_key);
    const char *tts_model = mano_settings_text(saved->online_tts_model);
    const char *mt_provider = mano_settings_text(saved->online_mt_provider);
    const char *mt_key_text = mano_settings_text(saved->online_mt_key);
    const char *mt_model = mano_settings_text(saved->online_mt_model);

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

    mano_asset_voice_backend_t backend;
    memset(&backend, 0, sizeof(backend));
    backend.tts_online = (ctx->voice_backend & 1U) != 0U;
    backend.mt_online = (ctx->voice_backend & 2U) != 0U;
    backend.online.tts_provider = boot_dup_text(tts_provider);
    backend.online.tts_key =
        tts_key.status == MANO_OK ? boot_dup_text(tts_key.text) : NULL;
    backend.online.tts_model = boot_dup_text(tts_model);
    backend.online.mt_provider = boot_dup_text(mt_provider);
    backend.online.mt_key =
        mt_key.status == MANO_OK ? boot_dup_text(mt_key.text) : NULL;
    backend.online.mt_model = boot_dup_text(mt_model);

    free(tts_key.text);
    free(mt_key.text);

    const bool started =
        mano_asset_voice_start(voice, ctx->room->voice_translation, &backend) ==
        MANO_OK;

    boot_free_online(&backend.online);

    if (!started) {
        mano_asset_voice_destroy(voice);
        boot_disable_voice(ctx);
        return;
    }

    ctx->voice = voice;
}

static void boot_queue_hash(mano_session_context_t *ctx, const char *path) {
    if (path == NULL || path[0] == '\0') {
        return;
    }

    const size_t size = strlen(path);

    for (size_t index = 0U; index < ctx->boot_hash_count; ++index) {
        const char *known = ctx->boot_hash_paths[index];

        if (known != NULL && strlen(known) == size &&
            memcmp(known, path, size) == 0) {
            return;
        }
    }

    char *copy = mano_net_str_dup(path, size);

    if (copy == NULL) {
        return;
    }

    char **grown =
        realloc(ctx->boot_hash_paths,
                (ctx->boot_hash_count + 1U) * sizeof(*ctx->boot_hash_paths));

    if (grown == NULL) {
        free(copy);
        return;
    }

    ctx->boot_hash_paths = grown;
    ctx->boot_hash_paths[ctx->boot_hash_count++] = copy;
    ctx->boot_hash_total = ctx->boot_hash_count;
}

/// Queues the room's preview image so the server can verify it before it
/// starts accepting peers.
static void boot_queue_hashes(mano_session_t *session,
                              mano_session_context_t *ctx) {
    if (ctx->game == NULL) {
        return;
    }

    const mano_game_t *game = (const mano_game_t *)ctx->game;
    const mano_store_t *store = mano_game_data(game);
    const mano_map_list_t *maps = mano_store_maps(store);
    const mano_server_data_t *data =
        (const mano_server_data_t *)mano_session_private_server_data(session);
    const size_t map_index = data != NULL ? data->map_index : 0U;

    if (store == NULL || maps == NULL || map_index >= maps->count) {
        return;
    }

    const char *thumbnail = maps->items[map_index].thumbnail;

    if (thumbnail == NULL || thumbnail[0] == '\0') {
        return;
    }

    const mano_text_result_t path =
        mano_store_path(store, thumbnail, strlen(thumbnail));

    if (path.status == MANO_OK && path.text != NULL) {
        boot_queue_hash(ctx, path.text);
    }

    free(path.text);
}

static void boot_bind_server(mano_session_t *session,
                             mano_session_context_t *ctx) {
    if (!ctx->host) {
        const char *host = ctx->join_host != NULL ? ctx->join_host : "";

        if (mano_session_private_client_connect(session, host,
                                                ctx->join_port) != MANO_OK) {
            boot_fail(session, "netConnectServerFailed",
                      sizeof("netConnectServerFailed") - 1U);
            return;
        }

        ctx->boot = (uint8_t)MANO_SESSION_BOOT_WAIT_READY;
        return;
    }

    if (ctx->server == NULL) {
        mano_server_data_t *data =
            (mano_server_data_t *)mano_session_private_server_data(session);

        if (data == NULL) {
            boot_fail(session, "netConnectServerFailed",
                      sizeof("netConnectServerFailed") - 1U);
            return;
        }

        ctx->server = mano_server_state_create(data);

        if (ctx->server == NULL) {
            boot_fail(session, "netConnectServerFailed",
                      sizeof("netConnectServerFailed") - 1U);
            return;
        }
    }

    if (mano_server_state_bind((mano_server_state_t *)ctx->server,
                               ctx->listen_port) != MANO_OK) {
        boot_fail(session, "errPortInvalid", sizeof("errPortInvalid") - 1U);
        return;
    }

    ctx->server_started = true;
    mano_log_message_args(MANO_LOG_LEVEL_INFO, "logServerStarted",
                          (unsigned long long)ctx->listen_port);
    boot_start_voice(ctx);
    boot_queue_hashes(session, ctx);
    ctx->boot = (uint8_t)MANO_SESSION_BOOT_PREPARE_ROLES;
}

static void boot_prepare_roles(mano_session_t *session,
                               mano_session_context_t *ctx) {
    mano_session_boot_collect(session);

    if (ctx->boot_hash_done < ctx->boot_hash_total) {
        return;
    }

    if (ctx->serve_only) {
        mano_session_boot_publish_local(session);
    }

    if (mano_session_stage(session) == MANO_SESSION_STAGE_CLOSED) {
        return;
    }

    ctx->boot = (uint8_t)MANO_SESSION_BOOT_CONNECT;
}

static void boot_connect(mano_session_t *session, mano_session_context_t *ctx) {
    if (ctx->serve_only) {
        ctx->boot = (uint8_t)MANO_SESSION_BOOT_DONE;
        mano_session_private_set_stage(session, MANO_SESSION_STAGE_SERVING);
        return;
    }

    if (!mano_session_private_client_connect(session, "127.0.0.1",
                                             ctx->listen_port)) {
        boot_fail(session, "netConnectServerFailed",
                  sizeof("netConnectServerFailed") - 1U);
        return;
    }

    ctx->client_connected = true;
    ctx->boot = (uint8_t)MANO_SESSION_BOOT_WAIT_READY;
}

static void boot_wait_ready(mano_session_t *session,
                            mano_session_context_t *ctx) {
    if (!ctx->welcome_received) {
        return;
    }

    if (ctx->voice != NULL &&
        mano_asset_voice_state((const mano_asset_voice_t *)ctx->voice) ==
            MANO_ASSET_VOICE_STATE_LOADING) {
        return;
    }

    if (ctx->host && ctx->host_roles && ctx->room != NULL &&
        ctx->room->voice_synthesis && ctx->voice != NULL) {
        ctx->boot = (uint8_t)MANO_SESSION_BOOT_VOICE_CLONE;
        return;
    }

    ctx->boot = (uint8_t)MANO_SESSION_BOOT_DONE;
    mano_session_private_set_stage(session, MANO_SESSION_STAGE_PREVIEW);
}

static void boot_clone_host_voices(mano_session_t *session,
                                   mano_session_context_t *ctx) {
    mano_session_voice_prep_queue(session);

    const mano_voice_prep_state_t progress =
        mano_session_voice_prep_progress(session);

    if (progress.done < progress.total) {
        return;
    }

    ctx->boot = (uint8_t)MANO_SESSION_BOOT_DONE;
    mano_session_private_set_stage(session, MANO_SESSION_STAGE_PREVIEW);
}

void mano_session_boot_advance(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx->boot == (uint8_t)MANO_SESSION_BOOT_DONE ||
        mano_session_stage(session) != MANO_SESSION_STAGE_CONNECTING) {
        return;
    }

    switch ((mano_session_boot_step_t)ctx->boot) {
    case MANO_SESSION_BOOT_BIND_SERVER:
        boot_bind_server(session, ctx);
        break;

    case MANO_SESSION_BOOT_PREPARE_ROLES:
        boot_prepare_roles(session, ctx);
        break;

    case MANO_SESSION_BOOT_CONNECT:
        boot_connect(session, ctx);
        break;

    case MANO_SESSION_BOOT_WAIT_READY:
        boot_wait_ready(session, ctx);
        break;

    case MANO_SESSION_BOOT_VOICE_CLONE:
        boot_clone_host_voices(session, ctx);
        break;

    case MANO_SESSION_BOOT_DONE:
        ctx->boot = (uint8_t)MANO_SESSION_BOOT_DONE;
        break;
    }
}

bool mano_session_boot_hash_next(mano_session_t *session) {
    if (session == NULL) {
        return false;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx->boot_hash_count == 0U) {
        return false;
    }

    const size_t index = ctx->boot_hash_done;

    if (index >= ctx->boot_hash_count) {
        return false;
    }

    const char *path = ctx->boot_hash_paths[index];
    mano_sha256_digest_t digest;

    if (path != NULL && mano_sha256_hash_file(path, &digest) == MANO_OK) {
        ++ctx->boot_hash_done;
        return true;
    }

    ++ctx->boot_hash_done;
    return false;
}

void mano_session_boot_collect(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    // One queued file is hashed per frame so a large preview never stalls a
    // frame while the loading screen is animating.
    if (ctx->boot_hash_done < ctx->boot_hash_count) {
        (void)mano_session_boot_hash_next(session);
    }

    if (ctx->boot_hash_done >= ctx->boot_hash_total) {
        ctx->boot_hash_done = ctx->boot_hash_total;
    }
}

char **mano_session_boot_paths(const mano_session_t *session,
                               size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0U;
    }

    if (session == NULL || out_count == NULL) {
        return NULL;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    *out_count = ctx->boot_hash_count;
    return ctx->boot_hash_paths;
}

void mano_session_boot_publish_local(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_resources_offer_character(session);
    mano_session_resources_offer_map(session);
    mano_session_resources_offer_prepared(session);
    mano_session_resources_update(session);
}

void mano_session_boot_start_voice(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    ctx->voice_started = mano_net_ticks();
}
