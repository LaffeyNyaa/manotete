#include "manotete/game/net/server_state.h"

#include <stdlib.h>
#include <string.h>

#include <enet/enet.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots_private.h"
#include "manotete/game/net/server_catalog.h"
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

    return state;
}

void mano_server_state_destroy(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    if (state->host != NULL) {
        enet_host_destroy(state->host);
        state->host = NULL;
    }

    if (state->data != NULL && state->data->bots != NULL) {
        mano_server_bots_destroy((mano_server_bots_t *)state->data->bots);
        state->data->bots = NULL;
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

    state->host = enet_host_create(&address, MANO_MAX_PLAYERS + 1U, 2U, 0U, 0U);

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

    state->data->room_open = false;
    (void)reason;
    (void)reason_size;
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
    mano_server_music_update(state);
}
