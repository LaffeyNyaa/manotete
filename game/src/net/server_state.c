#include "manotete/game/net/server_state.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include <enet/enet.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots_private.h"
#include "manotete/game/net/server_catalog.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_peers.h"
#include "manotete/game/net/server_private.h"
#include "manotete/game/net/server_resource_read.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/server_voice.h"

struct mano_server_state {
    mano_server_data_t *data;
    ENetHost *host;
    mano_byte_list_t room_buffer;
    mano_byte_list_t catalog_buffer;
    mano_byte_list_t download_buffer;
    /// One worker answering global-music length probes off the update thread.
    mano_task_pool_t *probe_pool;
    uint64_t ping_ticks;
    uint64_t accept_log_ticks;
};

mano_server_state_t *mano_server_state_create(mano_server_data_t *data) {
    if (data == NULL) {
        return NULL;
    }

    mano_server_state_t *state = calloc(1U, sizeof(*state));

    if (state == NULL) {
        return NULL;
    }

    state->data = data;
    data->ticks = 0;

    if (data->bots == NULL) {
        mano_server_bots_t *bots = mano_server_bots_create(data);

        if (bots != NULL) {
            data->bots = bots;
        }
    }

    if (data->bots != NULL) {
        mano_server_bots_private_attach_state((mano_server_bots_t *)data->bots,
                                              state);
    }

    // A failed pool leaves the probe API inert; the playlist then falls back
    // to its retry cadence instead of refusing to run.
    (void)mano_task_pool_create(1, &state->probe_pool);
    atomic_store(&data->music_probe_result, MANO_MUSIC_PROBE_OPEN);
    atomic_store(&data->preset_decoded_samples,
                 (uintptr_t)MANO_PRESET_DECODE_OPEN);
    atomic_store(&data->preset_decoded_rate, 0U);
    atomic_store(&data->preset_decoded_count, 0U);
    atomic_store(&data->preset_decode_token, 0U);
    data->preset_utterance = MANO_PRESET_UTTERANCE_BASE;

    return state;
}

void mano_server_state_destroy(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    // Joining the worker first keeps a probe from touching `data` after the
    // server has stopped owning it.
    mano_task_pool_destroy(state->probe_pool);
    state->probe_pool = NULL;

    if (state->host != NULL) {
        enet_host_destroy(state->host);
        state->host = NULL;
    }

    if (state->data != NULL && state->data->bots != NULL) {
        mano_server_bots_destroy((mano_server_bots_t *)state->data->bots);
        state->data->bots = NULL;
    }

    // Preset samples are plain malloc blocks owned by the data; drop them
    // before the data itself goes away with the state.
    if (state->data != NULL) {
        for (size_t index = 0U; index < state->data->preset_voices.count;
             ++index) {
            free(state->data->preset_voices.items[index].samples);
        }

        free(state->data->preset_voices.items);
        state->data->preset_voices.items = NULL;
        state->data->preset_voices.count = 0U;
        state->data->preset_voices.capacity = 0U;
    }

    mano_byte_list_destroy(&state->room_buffer);
    mano_byte_list_destroy(&state->catalog_buffer);
    mano_byte_list_destroy(&state->download_buffer);
    free(state);
}

mano_server_data_t *mano_server_state_data(mano_server_state_t *state) {
    return state != NULL ? state->data : NULL;
}

void *mano_server_state_host(mano_server_state_t *state) {
    return state != NULL ? (void *)state->host : NULL;
}

void *mano_server_state_probe_pool(mano_server_state_t *state) {
    return state != NULL ? (void *)state->probe_pool : NULL;
}

mano_status_t mano_server_state_bind(mano_server_state_t *state,
                                     uint16_t port) {
    if (state == NULL) {
        return MANO_ERR_INVALID;
    }

    if (state->host != NULL) {
        enet_host_destroy(state->host);
        state->host = NULL;
    }

    ENetAddress address;
    memset(&address, 0, sizeof(address));
    address.host = ENET_HOST_ANY;
    address.port = port;

    // The capacity applies to players who entered the room, so the connections
    // of everyone still on the join screen are kept on top of it.
    const size_t max_clients =
        (size_t)(state->data->capacity > 0 ? state->data->capacity : 1) +
        MANO_LOBBY_VIEWER_SLOTS;

    state->host = enet_host_create(&address, max_clients, 2U, 0U, 0U);

    if (state->host == NULL) {
        return MANO_ERR_IO;
    }

    state->data->port = port;
    state->data->started = true;
    return MANO_OK;
}

void mano_server_state_receive(mano_server_state_t *state, uint32_t peer_id,
                               uint32_t type, const void *data, size_t size) {
    (void)size;

    if (state == NULL) {
        return;
    }

    switch (mano_msg_from_wire(type)) {
    case MANO_MSG_HELLO:
        if (size >= sizeof(mano_message_hello_t)) {
            mano_server_handle_hello(state, peer_id,
                                     (const mano_message_hello_t *)data);
        }

        break;

    case MANO_MSG_JOIN:
        mano_server_handle_join(state, peer_id);
        break;

    case MANO_MSG_ENTER:
        if (size >= sizeof(mano_message_claim_t)) {
            mano_server_handle_enter(state, peer_id,
                                     (const mano_message_claim_t *)data);
        }

        break;

    case MANO_MSG_CHAT:
        if (size >= sizeof(mano_message_chat_t)) {
            mano_server_handle_chat(state, peer_id,
                                    (const mano_message_chat_t *)data);
        }

        break;

    case MANO_MSG_MOVE:
        if (size >= sizeof(mano_message_move_t)) {
            mano_server_handle_move(state, peer_id,
                                    (const mano_message_move_t *)data);
        }

        break;

    case MANO_MSG_TELEPORT:
        if (size >= sizeof(mano_message_teleport_t)) {
            mano_server_handle_teleport(state, peer_id,
                                        (const mano_message_teleport_t *)data);
        }

        break;

    case MANO_MSG_STAND:
        if (size >= sizeof(mano_message_stand_t)) {
            mano_server_handle_stand(state, peer_id,
                                     (const mano_message_stand_t *)data);
        }

        break;

    case MANO_MSG_EXPRESSION:
        if (size >= sizeof(mano_message_expression_t)) {
            mano_server_handle_expression(
                state, peer_id, (const mano_message_expression_t *)data);
        }

        break;

    case MANO_MSG_ADMIN_LOGIN:
        if (size >= sizeof(mano_message_admin_login_t)) {
            const mano_message_admin_login_t *login =
                (const mano_message_admin_login_t *)data;

            size_t password_size = 0U;

            const char *password = mano_wire_text(
                login->password, MANO_NET_PASSWORD_CAPACITY, &password_size);

            mano_server_handle_admin_login(state, peer_id, password,
                                           password_size);
        }

        break;

    case MANO_MSG_KICK:
        if (size >= sizeof(mano_message_kick_t)) {
            mano_server_handle_kick(
                state, peer_id, ((const mano_message_kick_t *)data)->target);
        }

        break;

    case MANO_MSG_BROADCAST:
        if (size >= sizeof(mano_message_broadcast_t)) {
            const mano_message_broadcast_t *message =
                (const mano_message_broadcast_t *)data;

            size_t text_size = 0U;

            const char *text = mano_wire_text(
                message->text, MANO_NET_CHAT_CAPACITY, &text_size);

            mano_server_handle_broadcast(state, peer_id, text, text_size);
        }

        break;

    case MANO_MSG_ITEM_LIST_REQUEST:
        mano_server_handle_item_list_request(state, peer_id);
        break;

    case MANO_MSG_ITEM_CREATE:
        mano_server_handle_item_create(state, peer_id, data, size);
        break;

    case MANO_MSG_ITEM_UPDATE:
        mano_server_handle_item_update(state, peer_id, data, size);
        break;

    case MANO_MSG_ITEM_DELETE:
        if (size >= sizeof(uint32_t)) {
            uint32_t id = 0U;
            memcpy(&id, data, sizeof(id));
            mano_server_handle_item_delete(state, peer_id, id);
        }

        break;

    case MANO_MSG_ITEM_ACTION:
        if (size >= sizeof(mano_message_item_action_request_t)) {
            mano_server_handle_item_action(
                state, peer_id,
                (const mano_message_item_action_request_t *)data);
        }

        break;

    case MANO_MSG_BOT_ADD:
        if (size >= sizeof(mano_message_claim_t)) {
            mano_server_handle_bot_add(state, peer_id,
                                       (const mano_message_claim_t *)data);
        }

        break;

    case MANO_MSG_BOT_LIST_REQUEST:
        mano_server_handle_bot_list(state, peer_id);
        break;

    case MANO_MSG_BOT_HISTORY_REQUEST:
        if (size >= sizeof(mano_message_bot_request_t)) {
            mano_server_handle_bot_history(
                state, peer_id, (const mano_message_bot_request_t *)data);
        }

        break;

    case MANO_MSG_ITEM_SYNC_CONFIRM:
        if (size >= sizeof(uint32_t)) {
            uint32_t generation = 0U;
            memcpy(&generation, data, sizeof(generation));
            mano_server_handle_item_sync_confirm(state, peer_id, generation);
        }

        break;

    case MANO_MSG_RESOURCE_PART:
        mano_server_handle_upload_part(state, peer_id, data, size);
        break;

    case MANO_MSG_UPLOAD_END:
        mano_server_handle_upload_done(state, peer_id);
        break;

    case MANO_MSG_RESOURCE_NEED:
        if (size >= MANO_HASH_SIZE) {
            mano_server_handle_resource_need(state, peer_id,
                                             (const uint8_t *)data);
        }

        break;

    default:
        break;
    }
}

void mano_server_state_send(mano_server_state_t *state, uint32_t peer_id,
                            uint32_t type, const void *data, size_t size,
                            bool reliable) {
    if (state == NULL || state->host == NULL) {
        return;
    }

    if (peer_id == 0U) {
        for (size_t index = 0U; index < state->data->peers.count; ++index) {
            const mano_server_peer_t *peer = &state->data->peers.items[index];

            if (peer->enet_peer != NULL) {
                mano_server_packet_enqueue(peer->enet_peer, type, data, size,
                                           reliable);
            }
        }

        return;
    }

    for (size_t index = 0U; index < state->data->peers.count; ++index) {
        const mano_server_peer_t *peer = &state->data->peers.items[index];

        if (peer->id == peer_id && peer->enet_peer != NULL) {
            mano_server_packet_enqueue(peer->enet_peer, type, data, size,
                                       reliable);

            break;
        }
    }
}

mano_byte_list_t *mano_server_private_room_buffer(mano_server_state_t *state) {
    return state != NULL ? &state->room_buffer : NULL;
}

mano_byte_list_t *
mano_server_private_catalog_buffer(mano_server_state_t *state) {
    return state != NULL ? &state->catalog_buffer : NULL;
}

mano_byte_list_t *
mano_server_private_download_buffer(mano_server_state_t *state) {
    return state != NULL ? &state->download_buffer : NULL;
}

void mano_server_state_open_room(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    state->data->room_open = true;
    state->data->ticks = 0;
}

void mano_server_state_close_room(mano_server_state_t *state,
                                  const char *reason, size_t reason_size) {
    if (state == NULL) {
        return;
    }

    if (!state->data->room_open) {
        return;
    }

    state->data->room_open = false;

    // The key travels rather than the host's text, so every client shows the
    // reason in its own language.
    mano_message_room_closed_t closed;
    memset(&closed, 0, sizeof(closed));
    mano_net_field_copy(closed.reason, sizeof(closed.reason),
                        reason != NULL ? reason : "netRoomClosed",
                        reason != NULL ? reason_size
                                       : sizeof("netRoomClosed") - 1U);

    mano_server_state_send(state, 0U, MANO_MSG_ROOM_CLOSED, &closed,
                           sizeof(closed), true);

    if (state->host != NULL) {
        enet_host_flush(state->host);

        for (size_t index = 0U; index < state->data->peers.count; ++index) {
            ENetPeer *peer =
                (ENetPeer *)state->data->peers.items[index].enet_peer;

            if (peer != NULL && peer->state == ENET_PEER_STATE_CONNECTED) {
                enet_peer_disconnect(peer, 0U);
            }
        }

        enet_host_flush(state->host);
    }
}

void mano_server_state_client_connected(mano_server_state_t *state,
                                        uint32_t peer_id, void *enet_peer) {
    (void)mano_server_peers_add(state, peer_id, enet_peer);
}

void mano_server_state_client_disconnected(mano_server_state_t *state,
                                           uint32_t peer_id) {
    if (state != NULL && state->data != NULL && state->data->bots != NULL) {
        mano_server_bots_drop_orphans((mano_server_bots_t *)state->data->bots,
                                      peer_id);
    }

    (void)mano_server_peers_drop(state, peer_id);
}

void mano_server_state_update(mano_server_state_t *state) {
    if (state == NULL || state->host == NULL) {
        return;
    }

    state->data->ticks = mano_net_ticks();
    const uint64_t now = state->data->ticks;

    ENetEvent event;

    while (enet_host_service(state->host, &event, 0U) > 0) {
        switch (event.type) {
        case ENET_EVENT_TYPE_CONNECT: {
            const uint32_t id = ++state->data->next_peer_id;

            mano_server_peer_t *peer =
                mano_server_peers_add(state, id, event.peer);

            if (peer != NULL) {
                peer->connected_ticks = now;
            }

            // Only the host's own loopback client is admitted while the room
            // is still being prepared; everyone else is told why and dropped.
            const uint32_t address =
                ENET_NET_TO_HOST_32(event.peer->address.host);
            const bool local = (address >> 24U) == 127U;

            if (local) {
                state->data->local_peer = id;
            } else if (!state->data->room_open) {
                mano_message_reject_t reject;
                memset(&reject, 0, sizeof(reject));
                mano_net_field_copy(reject.reason, sizeof(reject.reason),
                                    "netHostPreparing",
                                    sizeof("netHostPreparing") - 1U);

                mano_server_state_send(state, id, MANO_MSG_REJECT, &reject,
                                       sizeof(reject), true);

                if (peer != NULL) {
                    peer->disconnect_at = now + MANO_SERVER_KICK_DELAY_MS;
                }
            }

            break;
        }

        case ENET_EVENT_TYPE_RECEIVE: {
            uint32_t id = 0U;

            const mano_server_peer_t *peer =
                state->data->peers.items != NULL
                    ? mano_server_peer_by_enet(state->data, event.peer)
                    : NULL;

            if (peer != NULL) {
                id = peer->id;

                const uint32_t type =
                    (uint32_t)(uintptr_t)event.packet->userData;

                mano_server_state_receive(state, id, type, event.packet->data,
                                          event.packet->dataLength);
            }

            enet_packet_destroy(event.packet);
            break;
        }

        case ENET_EVENT_TYPE_DISCONNECT: {
            const mano_server_peer_t *peer =
                state->data->peers.items != NULL
                    ? mano_server_peer_by_enet(state->data, event.peer)
                    : NULL;

            if (peer != NULL) {
                mano_server_peers_drop(state, peer->id);
            }

            break;
        }

        case ENET_EVENT_TYPE_NONE:
            break;
        }
    }

    mano_server_peers_heartbeat(state);

    if (state->data->bots != NULL) {
        mano_server_bots_update((mano_server_bots_t *)state->data->bots);
    }

    mano_server_service_uploads(state);
    mano_server_read_collect(state);
    mano_server_update_downloads(state);
    mano_server_broadcast_room(state);
    mano_server_reclaim_resources(state);
    mano_server_log_memory(state);
    mano_server_script_update(state);
    mano_server_script_playback_update(state);
    mano_server_update_preset_voices(state);
    mano_server_music_update(state);
}
