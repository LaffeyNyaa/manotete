#include "manotete/game/net/session.h"

#include <stdlib.h>
#include <string.h>

#include <enet/enet.h>

#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/session_boot.h"
#include "manotete/game/net/session_bots.h"
#include "manotete/game/net/session_commands.h"
#include "manotete/game/net/session_downloads.h"
#include "manotete/game/net/session_items.h"
#include "manotete/game/net/session_loading.h"
#include "manotete/game/net/session_messages.h"
#include "manotete/game/net/session_net.h"
#include "manotete/game/net/session_private.h"
#include "manotete/game/net/session_resources.h"
#include "manotete/game/net/session_room.h"
#include "manotete/game/net/session_scripts.h"
#include "manotete/game/net/session_voice.h"

struct mano_session {
    mano_session_context_t context;
    mano_play_room_t room;
    uint8_t stage;
    ENetHost *client_host;
    ENetPeer *server_peer;
    uint64_t last_receive;
};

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

mano_session_t *mano_session_create(const mano_session_config_t *config) {
    if (config == NULL) {
        return NULL;
    }

    mano_session_t *session = calloc(1U, sizeof(*session));

    if (session == NULL) {
        return NULL;
    }

    mano_play_room_init(&session->room);
    mano_session_context_init(&session->context);
    session->stage = (uint8_t)MANO_SESSION_STAGE_IDLE;
    session->context.host = config->host;
    session->context.serve_only = config->serve_only;
    session->context.host_roles = config->host_roles;
    session->context.bots_allowed = config->bots;
    session->context.listen_port = config->port;
    session->context.join_port = config->join_port;
    session->context.voice_backend = config->voice_backend;
    session->context.room = &session->room;
    session->context.delta_time = 0.0F;
    session->context.progress_target = 1.0F;
    session->context.upload_index = 0U;
    session->context.voice_play_started = 0ULL;
    session->context.voice_playing_utterance = 0U;

    session->room.room_name = mano_net_str_dup(
        config->room_name,
        mano_text_length(config->room_name, sizeof(config->room_name)));

    session->room.map_id = mano_net_str_dup(
        config->map_id,
        mano_text_length(config->map_id, sizeof(config->map_id)));

    session->room.map_name = mano_net_str_dup(
        config->map_name,
        mano_text_length(config->map_name, sizeof(config->map_name)));

    if (session->room.room_name == NULL || session->room.map_id == NULL ||
        session->room.map_name == NULL) {
        mano_session_destroy(session);
        return NULL;
    }

    session->room.capacity =
        (uint32_t)(config->capacity > 0 ? config->capacity : MANO_MAX_PLAYERS);

    session->room.voice_synthesis = config->voice_synthesis;
    session->room.voice_translation =
        config->voice_synthesis && config->voice_translation;
    session->room.global_music_index = MANO_NO_MUSIC_INDEX;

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

    return session;
}

void mano_session_destroy(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    if (session->client_host != NULL) {
        enet_host_destroy(session->client_host);
        session->client_host = NULL;
    }

    mano_session_context_destroy(&session->context);
    mano_play_room_destroy(&session->room);
    free(session);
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

void mano_session_update(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    session->context.delta_time =
        session->context.last_ticks != 0ULL
            ? (float)(now - session->context.last_ticks) / 1000.0F
            : 0.0F;

    session->context.last_ticks = now;
    session->context.ticks = now;

    if (session->client_host != NULL) {
        ENetEvent event;

        while (enet_host_service(session->client_host, &event, 0U) > 0) {
            switch (event.type) {
            case ENET_EVENT_TYPE_CONNECT:
                session->server_peer = event.peer;
                session->context.client_connected = true;
                break;

            case ENET_EVENT_TYPE_RECEIVE: {
                const uint32_t type =
                    (uint32_t)(uintptr_t)event.packet->userData;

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

                mano_session_private_set_stage(session,
                                               MANO_SESSION_STAGE_CLOSED);

                break;

            case ENET_EVENT_TYPE_NONE:
                break;
            }
        }
    }

    if (session->context.host && session->context.server_started) {
        mano_session_room_serve(session);
        mano_session_boot_advance(session);
    } else {
        mano_session_net_try_claim(session);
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
