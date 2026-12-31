#include "manotete/game/net/session.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <enet/enet.h>

#include "manotete/engine/core/text.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/resource_store.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/session_boot.h"
#include "manotete/game/net/session_bots.h"
#include "manotete/game/net/session_commands.h"
#include "manotete/game/net/session_downloads.h"
#include "manotete/game/net/session_items.h"
#include "manotete/game/net/session_load.h"
#include "manotete/game/net/session_loading.h"
#include "manotete/game/net/session_messages.h"
#include "manotete/game/net/session_net.h"
#include "manotete/game/net/session_private.h"
#include "manotete/game/net/session_resources.h"
#include "manotete/game/net/session_room.h"
#include "manotete/game/net/session_scripts.h"
#include "manotete/game/net/session_voice.h"

#define MANO_SESSION_CONNECT_TIMEOUT_MS 8000ULL
#define MANO_SESSION_MAX_DELTA 0.25F
#define MANO_SESSION_CLIENT_CHANNELS 2U
#define MANO_SESSION_SERVER_CHANNELS 2U

struct mano_session {
    mano_session_context_t context;
    mano_play_room_t room;
    uint8_t stage;
    ENetHost *client_host;
    ENetPeer *server_peer;
    uint64_t last_receive;
    mano_server_data_t *server_data;
    bool hello_sent;
};

// ENet's initialize/deinitialize pair is process-wide; sessions may be
// created and destroyed repeatedly, so the library is kept alive while at
// least one session exists.
static uint32_t session_enet_users;

static bool session_enet_acquire(void) {
    if (session_enet_users == 0U && enet_initialize() != 0) {
        return false;
    }

    ++session_enet_users;
    return true;
}

static void session_enet_release(void) {
    --session_enet_users;

    if (session_enet_users == 0U) {
        enet_deinitialize();
    }
}

static void session_copy_field(char *out, size_t capacity, const char *text) {
    if (out == NULL || capacity == 0U) {
        return;
    }

    if (text == NULL) {
        out[0] = '\0';
        return;
    }

    const size_t size = mano_text_length(text, capacity - 1U);
    memcpy(out, text, size);
    out[size] = '\0';
}

static void session_send_hello(mano_session_t *session) {
    if (session == NULL || session->hello_sent ||
        session->server_peer == NULL) {
        return;
    }

    mano_session_context_t *ctx = &session->context;
    mano_message_hello_t hello;
    memset(&hello, 0, sizeof(hello));
    hello.version = MANO_PROTOCOL_VERSION;

    const char *nickname = "";

    if (ctx->game != NULL) {
        const char *buffer =
            mano_game_nickname_buffer((mano_game_t *)ctx->game);

        if (buffer != NULL && buffer[0] != '\0') {
            nickname = buffer;
        }
    }

    if (nickname[0] == '\0') {
        nickname = "Player";
    }

    session_copy_field(hello.nickname, sizeof(hello.nickname), nickname);
#ifdef MANO_PROJECT_VERSION
    session_copy_field(hello.game_version, sizeof(hello.game_version),
                       MANO_PROJECT_VERSION);
#endif

    snprintf(hello.player_uuid, sizeof(hello.player_uuid), "%08llx-%08llx",
             (unsigned long long)(mano_net_ticks() & 0xFFFFFFFFULL),
             (unsigned long long)((uintptr_t)session & 0xFFFFFFFFULL));

    if (mano_session_client_send(session, MANO_MSG_HELLO, &hello,
                                 sizeof(hello))) {
        session->hello_sent = true;
    }
}

void *mano_session_private_client_host(mano_session_t *session) {
    return session != NULL ? (void *)session->client_host : NULL;
}

void *mano_session_private_server_peer(mano_session_t *session) {
    return session != NULL ? (void *)session->server_peer : NULL;
}

uint64_t mano_session_private_note_receive(mano_session_t *session,
                                           uint64_t ticks) {
    if (session == NULL) {
        return 0ULL;
    }

    const uint64_t previous = session->last_receive;
    session->last_receive = ticks;
    return previous;
}

void mano_session_private_set_stage(mano_session_t *session,
                                    mano_session_stage_t stage) {
    if (session != NULL) {
        session->stage = (uint8_t)stage;
        session->context.stage = session->stage;
    }
}

void mano_session_private_fail(mano_session_t *session, const char *key,
                               size_t key_size) {
    if (session == NULL) {
        return;
    }

    (void)mano_net_str_set(&session->context.error, key, key_size);
    session->context.claim_requested = false;
    mano_session_private_set_stage(session, MANO_SESSION_STAGE_CLOSED);
}

bool mano_session_private_client_connect(mano_session_t *session,
                                         const char *host, uint16_t port) {
    if (session == NULL || session->client_host == NULL || host == NULL ||
        port == 0U) {
        return false;
    }

    ENetAddress address;
    memset(&address, 0, sizeof(address));

    if (enet_address_set_host(&address, host) != 0) {
        return false;
    }

    address.port = port;

    return enet_host_connect(session->client_host, &address,
                             MANO_SESSION_CLIENT_CHANNELS, 0) != NULL;
}

void *mano_session_private_server_data(mano_session_t *session) {
    return session != NULL ? (void *)session->server_data : NULL;
}

static mano_server_data_t *
session_server_data_create(const mano_session_config_t *config,
                           mano_play_room_t *room, uint32_t capacity) {
    mano_server_data_t *data = calloc(1U, sizeof(*data));

    if (data == NULL) {
        return NULL;
    }

    data->room = room;
    data->capacity = capacity;
    data->port = config->port;
    data->map_index = config->map_index;
    data->global_music_index = MANO_NO_MUSIC_INDEX;
    data->voice_synthesis = config->voice_synthesis;
    data->voice_translation = config->voice_translation;
    data->voice_backend = config->voice_backend;
    data->voice_online = (config->voice_backend & 1U) != 0U;
    data->mt_online = (config->voice_backend & 2U) != 0U;
    data->host_roles = config->host_roles;
    data->host_characters = config->host_roles;
    data->bots_allowed = config->bots;
    data->rng_state = mano_net_ticks() ^ (uint64_t)(uintptr_t)data;

    session_copy_field(data->room_name, sizeof(data->room_name),
                       config->room_name);
    session_copy_field(data->map_id, sizeof(data->map_id), config->map_id);
    session_copy_field(data->map_name, sizeof(data->map_name),
                       config->map_name);
    session_copy_field(data->admin_password, sizeof(data->admin_password),
                       config->admin_password);
    return data;
}

mano_session_t *mano_session_create(const mano_session_config_t *config) {
    if (config == NULL) {
        return NULL;
    }

    if (!session_enet_acquire()) {
        return NULL;
    }

    mano_session_t *session = calloc(1U, sizeof(*session));

    if (session == NULL) {
        session_enet_release();
        return NULL;
    }

    const uint64_t now = mano_net_ticks();

    mano_play_room_init(&session->room);
    mano_session_context_init(&session->context);
    session->stage = (uint8_t)MANO_SESSION_STAGE_CONNECTING;
    session->context.stage = session->stage;
    session->context.game = config->game;
    session->context.host = config->host;
    session->context.serve_only = config->serve_only;
    session->context.host_roles = config->host_roles;
    session->context.bots_allowed = config->bots;
    session->context.listen_port = config->port;
    session->context.join_port = config->join_port;
    session->context.voice_backend = config->voice_backend;
    session->context.room = &session->room;
    session->context.delta_time = 0.0F;
    session->context.progress_target = 0.0F;
    session->context.progress_shown = 0.0F;
    session->context.upload_index = 0U;
    session->context.voice_play_started = 0ULL;
    session->context.voice_playing_utterance = 0U;
    session->context.connect_started = now;
    session->context.last_ticks = now;
    session->context.speed_ticks = now;
    session->context.last_reported_missing = 0xFFFFFFFFU;
    session->context.boot = (uint8_t)MANO_SESSION_BOOT_BIND_SERVER;
    session->context.loading_step = (uint8_t)MANO_SESSION_LOADING_START_SERVER;

    session->room.room_name = mano_net_str_dup(
        config->room_name,
        mano_text_length(config->room_name, sizeof(config->room_name)));

    session->room.map_id = mano_net_str_dup(
        config->map_id,
        mano_text_length(config->map_id, sizeof(config->map_id)));

    session->room.map_name = mano_net_str_dup(
        config->map_name,
        mano_text_length(config->map_name, sizeof(config->map_name)));

    session->context.join_host = mano_net_str_dup(
        config->join_host,
        mano_text_length(config->join_host, sizeof(config->join_host)));

    session->context.admin_password =
        mano_net_str_dup(config->admin_password,
                         mano_text_length(config->admin_password,
                                          sizeof(config->admin_password)));

    session->context.bots_provider = mano_net_str_dup(
        config->bots_provider,
        mano_text_length(config->bots_provider, sizeof(config->bots_provider)));

    session->context.bots_model = mano_net_str_dup(
        config->bots_model,
        mano_text_length(config->bots_model, sizeof(config->bots_model)));

    session->context.bots_key = mano_net_str_dup(
        config->bots_key,
        mano_text_length(config->bots_key, sizeof(config->bots_key)));

    if (session->room.room_name == NULL || session->room.map_id == NULL ||
        session->room.map_name == NULL || session->context.join_host == NULL ||
        session->context.admin_password == NULL ||
        session->context.bots_provider == NULL ||
        session->context.bots_model == NULL ||
        session->context.bots_key == NULL) {
        mano_session_destroy(session);
        return NULL;
    }

    session->room.capacity =
        (uint32_t)(config->capacity > 0 ? config->capacity : MANO_MAX_PLAYERS);

    session->room.voice_synthesis = config->voice_synthesis;
    session->room.voice_translation =
        config->voice_synthesis && config->voice_translation;
    session->room.global_music_index = MANO_NO_MUSIC_INDEX;

    const char *user_dir = "";

    if (config->game != NULL) {
        const mano_store_t *store =
            mano_game_data((const mano_game_t *)config->game);

        if (store != NULL && mano_store_user_dir(store) != NULL) {
            user_dir = mano_store_user_dir(store);
        }
    }

    session->context.resources =
        mano_resource_store_create(user_dir, strlen(user_dir));

    if (config->host) {
        session->server_data = session_server_data_create(
            config, &session->room, session->room.capacity);

        if (session->server_data == NULL) {
            mano_session_destroy(session);
            return NULL;
        }

        // The host reads its library through the owning context, so script
        // playbacks flatten against the store this machine already holds.
        session->server_data->owner = &session->context;
    }

    if (!config->serve_only) {
        session->client_host =
            enet_host_create(NULL, 1U, MANO_SESSION_CLIENT_CHANNELS, 0U, 0U);

        if (session->client_host == NULL) {
            mano_session_destroy(session);
            return NULL;
        }
    }

    return session;
}

void mano_session_close_room(mano_session_t *session, const char *reason_key,
                             size_t reason_size) {
    if (session == NULL || session->context.server == NULL) {
        return;
    }

    mano_server_state_close_room(
        (mano_server_state_t *)session->context.server,
        reason_key != NULL ? reason_key : "netRoomClosed",
        reason_key != NULL ? reason_size : sizeof("netRoomClosed") - 1U);
}

mano_text_result_t mano_session_error_text(const mano_session_t *session) {
    if (session == NULL || session->context.error == NULL ||
        session->context.error[0] == '\0') {
        return (mano_text_result_t){MANO_ERR_NOT_FOUND, NULL};
    }

    const char *key = session->context.error;
    const char *translated =
        mano_locale_tr(mano_locale_instance(), key, strlen(key));
    const char *text = translated != NULL ? translated : key;
    const size_t size = strlen(text);
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    memcpy(copy, text, size + 1U);
    return (mano_text_result_t){MANO_OK, copy};
}

void mano_session_destroy(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    if (session->context.server != NULL) {
        mano_server_state_destroy(
            (mano_server_state_t *)session->context.server);
        session->context.server = NULL;
    }

    free(session->server_data);
    session->server_data = NULL;

    if (session->client_host != NULL) {
        if (session->server_peer != NULL) {
            enet_peer_disconnect_now(session->server_peer, 0U);
        }

        enet_host_flush(session->client_host);
        enet_host_destroy(session->client_host);
        session->client_host = NULL;
        session->server_peer = NULL;
    }

    if (session->context.resources != NULL) {
        mano_resource_store_destroy(
            (mano_resource_store_t *)session->context.resources);
        session->context.resources = NULL;
    }

    mano_session_context_destroy(&session->context);
    mano_play_room_destroy(&session->room);
    free(session);

    session_enet_release();
}

mano_session_context_t *mano_session_context(mano_session_t *session) {
    return session != NULL ? &session->context : NULL;
}

const mano_play_room_t *mano_session_room_const(const mano_session_t *session) {
    return session != NULL ? &session->room : NULL;
}

mano_play_room_t *mano_session_room(mano_session_t *session) {
    return session != NULL ? &session->room : NULL;
}

mano_session_stage_t mano_session_stage(const mano_session_t *session) {
    return session != NULL ? (mano_session_stage_t)session->stage
                           : MANO_SESSION_STAGE_IDLE;
}

bool mano_session_observer_mode(const mano_session_t *session) {
    return session != NULL && session->room.observer;
}

bool mano_session_can_speak(const mano_session_t *session) {
    if (session == NULL || session->stage != MANO_SESSION_STAGE_PLAYING ||
        session->room.observer) {
        return false;
    }

    return mano_session_cooldown_remaining(session, mano_net_ticks()) == 0U;
}

uint32_t mano_session_cooldown_remaining(const mano_session_t *session,
                                         uint64_t now_ms) {
    if (session == NULL) {
        return 0U;
    }

    uint32_t remaining = 0U;

    for (size_t index = 0U; index < session->context.cooldowns.count; ++index) {
        const mano_message_cooldown_t *cooldown =
            &session->context.cooldowns.items[index];

        if (cooldown->remaining_ms > remaining) {
            remaining = cooldown->remaining_ms;
        }
    }

    (void)now_ms;
    return remaining;
}

bool mano_session_client_send(mano_session_t *session, uint32_t type,
                              const void *data, size_t size) {
    if (session == NULL || session->server_peer == NULL ||
        type >= MANO_MSG_COUNT) {
        return false;
    }

    ENetPacket *packet =
        enet_packet_create(data, size, ENET_PACKET_FLAG_RELIABLE);

    if (packet == NULL) {
        return false;
    }

    packet->userData = (void *)(uintptr_t)type;

    if (enet_peer_send(session->server_peer, 0U, packet) < 0) {
        enet_packet_destroy(packet);
        return false;
    }

    return true;
}

static void session_poll_client(mano_session_t *session, uint64_t now) {
    if (session->client_host == NULL) {
        return;
    }

    ENetEvent event;

    while (enet_host_service(session->client_host, &event, 0U) > 0) {
        switch (event.type) {
        case ENET_EVENT_TYPE_CONNECT:
            session->server_peer = event.peer;
            session->context.client_connected = true;
            session->hello_sent = false;
            session_send_hello(session);
            break;

        case ENET_EVENT_TYPE_RECEIVE: {
            const uint32_t type = (uint32_t)(uintptr_t)event.packet->userData;
            const uint64_t previous =
                mano_session_private_note_receive(session, now);

            if (previous != 0ULL) {
                session->context.speed_received_bytes +=
                    event.packet->dataLength;
            }

            mano_session_handle_client_packet(session, 0U, type,
                                              event.packet->data,
                                              event.packet->dataLength);

            enet_packet_destroy(event.packet);
            break;
        }

        case ENET_EVENT_TYPE_DISCONNECT:
            session->server_peer = NULL;
            session->context.client_connected = false;

            if (session->stage != MANO_SESSION_STAGE_CLOSED) {
                mano_session_private_fail(session, "netDisconnected",
                                          sizeof("netDisconnected") - 1U);
            }

            break;

        case ENET_EVENT_TYPE_NONE:
            break;
        }
    }
}

static void session_open_room_when_ready(mano_session_t *session) {
    if (session == NULL || session->context.server == NULL) {
        return;
    }

    const uint8_t stage = session->context.stage;

    if (stage != MANO_SESSION_STAGE_PREVIEW &&
        stage != MANO_SESSION_STAGE_SERVING) {
        return;
    }

    mano_server_data_t *data =
        mano_server_state_data((mano_server_state_t *)session->context.server);

    if (data != NULL && !data->room_open) {
        mano_server_state_open_room(
            (mano_server_state_t *)session->context.server);
    }
}

static void session_try_send_join(mano_session_t *session) {
    mano_session_context_t *ctx = &session->context;

    if (ctx->joined || ctx->join_sent || ctx->room == NULL ||
        ctx->room->self_id == 0U ||
        session->stage != MANO_SESSION_STAGE_PREVIEW) {
        return;
    }

    const uint32_t empty = 0U;

    if (mano_session_client_send(session, MANO_MSG_JOIN, &empty,
                                 sizeof(empty))) {
        ctx->joined = true;
        ctx->join_sent = true;
    }
}

static void session_send_ready(mano_session_t *session) {
    mano_session_context_t *ctx = &session->context;

    if (ctx->ready_sent) {
        return;
    }

    const uint32_t empty = 0U;

    if (!mano_session_client_send(session, MANO_MSG_READY, &empty,
                                  sizeof(empty))) {
        return;
    }

    ctx->ready_sent = true;
    ctx->loading_step = (uint8_t)MANO_SESSION_LOADING_WAIT;
    ctx->waiting_reason = (uint8_t)MANO_ACCEPT_WAIT_NONE;
    ctx->wait_player = 0U;
    ctx->wait_missing = 0U;
    ctx->wait_status_received = false;
}

static void session_run_load_task(mano_session_t *session) {
    mano_session_context_t *ctx = &session->context;

    if (ctx->room == NULL) {
        return;
    }

    if (ctx->load_task == 0U) {
        mano_session_load_map(session);
    } else {
        const size_t index = (size_t)ctx->load_task - 1U;

        if (index < ctx->room->players.count) {
            mano_session_load_character(session,
                                        &ctx->room->players.items[index]);
        }
    }

    ++ctx->load_task;
}

static void session_advance_loading(mano_session_t *session) {
    mano_session_context_t *ctx = &session->context;

    switch ((mano_session_loading_phase_t)ctx->loading_step) {
    case MANO_SESSION_LOADING_SYNC: {
        const bool uploads_settled =
            ctx->uploads_done || ctx->owned.count == 0U;

        const uint32_t missing =
            ctx->resources != NULL
                ? mano_resource_store_missing_count(
                      (const mano_resource_store_t *)ctx->resources)
                : 0U;

        if (ctx->catalog_complete && uploads_settled && missing == 0U) {
            ctx->loading_step = (uint8_t)MANO_SESSION_LOADING_LOAD;
            ctx->load_task = 0U;
            ctx->load_tasks =
                (uint32_t)(ctx->room != NULL ? ctx->room->players.count : 0U) +
                1U;
        }

        break;
    }

    case MANO_SESSION_LOADING_LOAD:
        if (ctx->load_task < ctx->load_tasks) {
            session_run_load_task(session);
            return;
        }

        if (ctx->game != NULL && mano_game_assets(ctx->game) != NULL &&
            mano_asset_cache_pending(mano_game_assets(ctx->game)) != 0U) {
            return;
        }

        ctx->loading_step = (uint8_t)MANO_SESSION_LOADING_VOICE_CLONE;
        break;

    case MANO_SESSION_LOADING_VOICE_CLONE: {
        if (ctx->room != NULL && ctx->room->voice_synthesis) {
            mano_session_voice_prep_queue(session);

            const mano_voice_prep_state_t progress =
                mano_session_voice_prep_progress(session);

            if (progress.done < progress.total) {
                return;
            }
        }

        session_send_ready(session);
        break;
    }

    case MANO_SESSION_LOADING_WAIT:
    case MANO_SESSION_LOADING_START_SERVER:
    default:
        break;
    }
}

void mano_session_update(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = &session->context;
    const uint64_t now = mano_net_ticks();

    ctx->delta_time = ctx->last_ticks != 0ULL
                          ? (float)(now - ctx->last_ticks) / 1000.0F
                          : 0.0F;

    if (ctx->delta_time > MANO_SESSION_MAX_DELTA) {
        ctx->delta_time = MANO_SESSION_MAX_DELTA;
    }

    ctx->last_ticks = now;
    ctx->ticks = now;

    session_poll_client(session, now);

    if (ctx->server != NULL) {
        mano_server_state_t *server = (mano_server_state_t *)ctx->server;

        mano_server_state_update(server);

        ENetHost *host = (ENetHost *)mano_server_state_host(server);

        if (host != NULL) {
            enet_host_flush(host);
        }
    }

    if (session->stage == MANO_SESSION_STAGE_CLOSED) {
        mano_session_update_loading(session);
        return;
    }

    if (session->stage == MANO_SESSION_STAGE_CONNECTING) {
        mano_session_boot_advance(session);

        if (session->stage == MANO_SESSION_STAGE_CLOSED) {
            mano_session_update_loading(session);
            return;
        }
    }

    if (!ctx->serve_only && session->stage == MANO_SESSION_STAGE_CONNECTING &&
        !ctx->welcome_received &&
        now - ctx->connect_started > MANO_SESSION_CONNECT_TIMEOUT_MS) {
        mano_session_private_fail(session, "netConnectServerFailed",
                                  sizeof("netConnectServerFailed") - 1U);
        mano_session_update_loading(session);
        return;
    }

    if (ctx->host && ctx->server != NULL) {
        session_open_room_when_ready(session);
        mano_session_room_serve(session);
    }

    session_try_send_join(session);
    mano_session_net_try_claim(session);

    if (session->stage == MANO_SESSION_STAGE_LOADING) {
        session_advance_loading(session);
    }

    if (session->client_host != NULL) {
        enet_host_flush(session->client_host);
    }

    mano_session_boot_collect(session);
    mano_session_resources_update(session);
    mano_session_downloads_retry(session, now);
    mano_session_pump_client_events(session);
    mano_session_update_loading(session);
    mano_session_update_speed(session, now);
    mano_session_items_pump_images(session);
    mano_session_scripts_update(session);
    mano_session_bot_pump(session);
}
