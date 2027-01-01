#include "manotete/engine/network/stack.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/network/net_types.h"
#include "manotete/engine/network/reliable.h"
#include "manotete/engine/network/socket.h"
#include "manotete/engine/network/wire.h"

// Channel 0 carries reliable traffic and channel 1 lossy bursts; the mechanism
// follows the channel so a sender never queues reliable data it cannot see.
static const uint8_t RELIABLE_CHANNEL = 0U;

// A handshake the server has not answered yet is retried on this cadence.
static const uint64_t CONNECT_RETRY_MS = 1000ULL;

// One datagram never exceeds a fragment payload plus a DATA header.
#define MANO_NET_MAX_DATAGRAM_SIZE                                             \
    (MANO_NET_BASE_HEADER_SIZE + MANO_NET_DATA_HEADER_EXTRA +                  \
     MANO_NET_FRAGMENT_SIZE)

struct mano_net_peer {
    mano_net_host_t *owner;
    mano_net_address_t address;
    bool used;
    bool connected;
    uint32_t user_id;
    mano_net_outbox_t outbox[2];
    mano_net_inbox_t inbox[2];
    uint32_t next_unreliable_seq;
    uint64_t last_receive_ms;
    uint64_t last_send_ms;
};

struct mano_net_host {
    mano_net_socket_t *socket;
    bool listening;
    bool destroyed;
    mano_net_peer_t *peers;
    size_t peer_count;
    // Slots disconnected locally while no event callback was running report
    // themselves at the next poll.
    mano_net_peer_t **pending_disconnects;
    size_t pending_disconnect_count;
};

// Context threaded through the reliable layer's callbacks: it either sends a
// datagram for the pump or reports a reassembled message to the caller.
typedef struct {
    mano_net_host_t *host;
    mano_net_peer_t *peer;
    mano_net_event_fn_t on_event;
    void *user;
} deliver_context_t;

static mano_net_peer_t *find_peer_by_address(mano_net_host_t *host,
                                             mano_net_address_t address) {
    for (size_t index = 0U; index < host->peer_count; ++index) {
        mano_net_peer_t *peer = &host->peers[index];

        if (peer->used && peer->address.host == address.host &&
            peer->address.port == address.port) {
            return peer;
        }
    }

    return NULL;
}

static mano_net_peer_t *find_free_peer(mano_net_host_t *host) {
    for (size_t index = 0U; index < host->peer_count; ++index) {
        if (!host->peers[index].used) {
            return &host->peers[index];
        }
    }

    return NULL;
}

static void send_raw(mano_net_host_t *host, mano_net_peer_t *peer,
                     const uint8_t *data, size_t size) {
    mano_net_socket_send(host->socket, peer->address, data, size);
}

static void send_raw_timed(mano_net_host_t *host, mano_net_peer_t *peer,
                           const uint8_t *data, size_t size, uint64_t now_ms) {
    send_raw(host, peer, data, size);
    peer->last_send_ms = now_ms;
}

static void send_command(mano_net_host_t *host, mano_net_peer_t *peer,
                         mano_net_command_t cmd, uint64_t now_ms) {
    uint8_t datagram[MANO_NET_BASE_HEADER_SIZE];

    const size_t size =
        mano_net_wire_command(datagram, sizeof(datagram), cmd, 0U);

    send_raw_timed(host, peer, datagram, size, now_ms);
}

static bool emit_event(mano_net_host_t *host, mano_net_event_fn_t on_event,
                       void *user, mano_net_event_kind_t kind,
                       mano_net_peer_t *peer, uint32_t type, const void *data,
                       size_t size) {
    const mano_net_event_t event = {kind, peer, type, data, size};
    on_event(user, &event);
    // A callback is free to destroy the host it was called for.
    return !host->destroyed;
}

static void deliver_message(void *user, uint32_t type, const uint8_t *data,
                            size_t size) {
    deliver_context_t *context = user;

    (void)emit_event(context->host, context->on_event, context->user,
                     MANO_NET_EVENT_RECEIVE, context->peer, type, data, size);
}

static void send_ack(mano_net_host_t *host, mano_net_peer_t *peer) {
    uint32_t cum_seq = 0U;
    uint64_t ack_bits = 0ULL;

    mano_net_inbox_ack_state(&peer->inbox[0], &cum_seq, &ack_bits);

    uint8_t datagram[MANO_NET_BASE_HEADER_SIZE + MANO_NET_ACK_HEADER_EXTRA];

    const size_t size = mano_net_wire_ack(datagram, sizeof(datagram),
                                          RELIABLE_CHANNEL, cum_seq, ack_bits);

    send_raw(host, peer, datagram, size);
}

static void free_peer(mano_net_peer_t *peer) {
    peer->used = false;
    peer->connected = false;
    peer->user_id = 0U;
    peer->next_unreliable_seq = 0U;
    peer->last_receive_ms = 0ULL;
    peer->last_send_ms = 0ULL;
    mano_net_outbox_clear(&peer->outbox[0]);
    mano_net_outbox_clear(&peer->outbox[1]);
    mano_net_inbox_clear(&peer->inbox[0]);
    mano_net_inbox_clear(&peer->inbox[1]);
}

static void handle_connect(mano_net_host_t *host, mano_net_address_t from,
                           uint64_t now_ms, mano_net_event_fn_t on_event,
                           void *user) {
    if (!host->listening) {
        return;
    }

    mano_net_peer_t *peer = find_peer_by_address(host, from);

    if (peer != NULL) {
        // A handshake answer lost on the way back makes the client retry; the
        // acceptance is simply sent again.
        send_command(host, peer, MANO_NET_CMD_ACCEPT, now_ms);
        return;
    }

    peer = find_free_peer(host);

    if (peer == NULL) {
        return;
    }

    peer->used = true;
    peer->connected = true;
    peer->address = from;
    peer->last_receive_ms = now_ms;

    send_command(host, peer, MANO_NET_CMD_ACCEPT, now_ms);

    (void)emit_event(host, on_event, user, MANO_NET_EVENT_CONNECTED, peer, 0U,
                     NULL, 0U);
}

static void handle_accept(mano_net_host_t *host, mano_net_address_t from,
                          uint64_t now_ms, mano_net_event_fn_t on_event,
                          void *user) {
    if (host->listening) {
        return;
    }

    mano_net_peer_t *peer = find_peer_by_address(host, from);

    if (peer == NULL || peer->connected) {
        return;
    }

    peer->connected = true;
    peer->last_receive_ms = now_ms;

    (void)emit_event(host, on_event, user, MANO_NET_EVENT_CONNECTED, peer, 0U,
                     NULL, 0U);
}

static void handle_data(mano_net_host_t *host, mano_net_peer_t *peer,
                        const mano_net_datagram_t *datagram, uint64_t now_ms,
                        mano_net_event_fn_t on_event, void *user) {
    peer->last_receive_ms = now_ms;

    const bool reliable = datagram->channel == RELIABLE_CHANNEL;
    const size_t mechanism = reliable ? 0U : 1U;

    deliver_context_t context = {host, peer, on_event, user};

    mano_net_inbox_receive(
        &peer->inbox[mechanism], reliable, datagram->seq, datagram->type,
        datagram->frag_index, datagram->frag_count, datagram->total_size,
        datagram->payload, datagram->size, now_ms, deliver_message, &context);

    // The delivery callback may have destroyed the host mid-message.
    if (host->destroyed) {
        return;
    }

    if (reliable) {
        send_ack(host, peer);
    }
}

static void handle_ack(mano_net_peer_t *peer,
                       const mano_net_datagram_t *datagram, uint64_t now_ms) {
    peer->last_receive_ms = now_ms;
    mano_net_outbox_on_ack(&peer->outbox[0], datagram->seq, datagram->ack_bits,
                           now_ms);
}

static void drop_peer(mano_net_host_t *host, mano_net_peer_t *peer,
                      mano_net_event_kind_t kind, mano_net_event_fn_t on_event,
                      void *user) {
    free_peer(peer);
    (void)emit_event(host, on_event, user, kind, peer, 0U, NULL, 0U);
}

static void check_timeouts(mano_net_host_t *host, uint64_t now_ms,
                           mano_net_event_fn_t on_event, void *user) {
    for (size_t index = 0U; index < host->peer_count; ++index) {
        mano_net_peer_t *peer = &host->peers[index];

        if (!peer->used ||
            now_ms - peer->last_receive_ms <= MANO_NET_TIMEOUT_MS) {
            continue;
        }

        // A client that never finished its handshake lost it before the
        // connection existed, so the same event reports a failed join.
        drop_peer(host, peer,
                  peer->connected ? MANO_NET_EVENT_DISCONNECTED
                                  : MANO_NET_EVENT_CONNECT_FAILED,
                  on_event, user);
    }
}

mano_net_host_t *mano_net_host_create(size_t peer_capacity) {
    if (peer_capacity == 0U) {
        return NULL;
    }

    mano_net_host_t *host = calloc(1U, sizeof(*host));

    if (host == NULL) {
        return NULL;
    }

    host->peers = calloc(peer_capacity, sizeof(*host->peers));

    if (host->peers == NULL) {
        free(host);
        return NULL;
    }

    host->peer_count = peer_capacity;

    host->pending_disconnects =
        calloc(peer_capacity, sizeof(*host->pending_disconnects));

    if (host->pending_disconnects == NULL) {
        free(host->peers);
        free(host);
        return NULL;
    }

    for (size_t index = 0U; index < peer_capacity; ++index) {
        host->peers[index].owner = host;
        mano_net_outbox_init(&host->peers[index].outbox[0]);
        mano_net_outbox_init(&host->peers[index].outbox[1]);
        mano_net_inbox_init(&host->peers[index].inbox[0]);
        mano_net_inbox_init(&host->peers[index].inbox[1]);
    }

    return host;
}

void mano_net_host_destroy(mano_net_host_t *host) {
    if (host == NULL || host->destroyed) {
        return;
    }

    host->destroyed = true;

    mano_net_socket_close(host->socket);
    host->socket = NULL;

    for (size_t index = 0U; index < host->peer_count; ++index) {
        mano_net_peer_t *peer = &host->peers[index];

        peer->used = false;
        mano_net_outbox_clear(&peer->outbox[0]);
        mano_net_outbox_clear(&peer->outbox[1]);
        mano_net_inbox_clear(&peer->inbox[0]);
        mano_net_inbox_clear(&peer->inbox[1]);
    }

    free(host->pending_disconnects);
    free(host->peers);
    free(host);
}

mano_status_t mano_net_host_listen(mano_net_host_t *host, uint16_t port) {
    if (host == NULL || port == 0U) {
        return MANO_ERR_INVALID;
    }

    if (host->socket != NULL) {
        return MANO_ERR_STATE;
    }

    host->socket = mano_net_socket_open(port);

    if (host->socket == NULL) {
        return MANO_ERR_IO;
    }

    host->listening = true;

    return MANO_OK;
}

mano_status_t mano_net_host_connect(mano_net_host_t *host, const char *address,
                                    size_t address_size, uint16_t port) {
    if (host == NULL || address == NULL || address_size == 0U || port == 0U) {
        return MANO_ERR_INVALID;
    }

    if (host->socket != NULL) {
        return MANO_ERR_STATE;
    }

    mano_net_address_t remote;

    if (mano_net_address_resolve(address, address_size, port, &remote) !=
        MANO_OK) {
        return MANO_ERR_NOT_FOUND;
    }

    host->socket = mano_net_socket_open(0U);

    if (host->socket == NULL) {
        return MANO_ERR_IO;
    }

    mano_net_peer_t *peer = &host->peers[0];
    peer->used = true;
    peer->connected = false;
    peer->address = remote;
    peer->last_send_ms = 0ULL;

    return MANO_OK;
}

static bool pump_emit(void *user, const uint8_t *data, size_t size) {
    deliver_context_t *context = user;
    send_raw(context->host, context->peer, data, size);
    return true;
}

size_t mano_net_host_peer_count(const mano_net_host_t *host) {
    return host != NULL ? host->peer_count : 0U;
}

mano_net_peer_t *mano_net_host_peer(mano_net_host_t *host, size_t index) {
    if (host == NULL || index >= host->peer_count) {
        return NULL;
    }

    return &host->peers[index];
}

void mano_net_host_flush(mano_net_host_t *host, uint64_t now_ms) {
    if (host == NULL || host->destroyed || host->socket == NULL) {
        return;
    }

    for (size_t index = 0U; index < host->peer_count; ++index) {
        mano_net_peer_t *peer = &host->peers[index];

        if (!peer->used) {
            continue;
        }

        if (peer->connected) {
            if (peer->last_send_ms != 0ULL &&
                now_ms - peer->last_send_ms >= MANO_NET_KEEPALIVE_MS) {
                send_command(host, peer, MANO_NET_CMD_PING, now_ms);
            }

            deliver_context_t context = {host, peer, NULL, NULL};

            mano_net_outbox_pump(&peer->outbox[0], now_ms, RELIABLE_CHANNEL,
                                 pump_emit, &context);

            continue;
        }

        // A handshake the server has not answered yet is retried until the
        // timeout check gives up on it.
        if (peer->last_send_ms == 0ULL ||
            now_ms - peer->last_send_ms >= CONNECT_RETRY_MS) {
            send_command(host, peer, MANO_NET_CMD_CONNECT, now_ms);
        }
    }
}

void mano_net_host_poll(mano_net_host_t *host, uint64_t now_ms,
                        mano_net_event_fn_t on_event, void *user) {
    if (host == NULL || host->destroyed || host->socket == NULL) {
        return;
    }

    for (size_t index = 0U; index < host->pending_disconnect_count; ++index) {
        if (!emit_event(host, on_event, user, MANO_NET_EVENT_DISCONNECTED,
                        host->pending_disconnects[index], 0U, NULL, 0U)) {
            host->pending_disconnect_count = 0U;
            return;
        }
    }

    host->pending_disconnect_count = 0U;

    for (;;) {
        uint8_t buffer[MANO_NET_MAX_DATAGRAM_SIZE];
        mano_net_address_t from;
        size_t received = 0U;

        if (!mano_net_socket_receive(host->socket, buffer, sizeof(buffer),
                                     &from, &received)) {
            break;
        }

        mano_net_datagram_t datagram;

        if (mano_net_wire_decode(buffer, received, &datagram) != MANO_OK) {
            continue;
        }

        mano_net_peer_t *peer = find_peer_by_address(host, from);

        switch (datagram.cmd) {
        case MANO_NET_CMD_CONNECT:
            handle_connect(host, from, now_ms, on_event, user);

            break;

        case MANO_NET_CMD_ACCEPT:
            handle_accept(host, from, now_ms, on_event, user);

            break;

        case MANO_NET_CMD_DATA:
            if (peer != NULL) {
                handle_data(host, peer, &datagram, now_ms, on_event, user);
            }

            break;

        case MANO_NET_CMD_ACK:
            if (peer != NULL) {
                handle_ack(peer, &datagram, now_ms);
            }

            break;

        case MANO_NET_CMD_DISCONNECT:
            if (peer != NULL && peer->used) {
                drop_peer(host, peer, MANO_NET_EVENT_DISCONNECTED, on_event,
                          user);
            }

            break;

        case MANO_NET_CMD_PING:
            if (peer != NULL) {
                peer->last_receive_ms = now_ms;
            }

            break;

        default:
            break;
        }

        if (host->destroyed) {
            return;
        }
    }

    check_timeouts(host, now_ms, on_event, user);
}

mano_status_t mano_net_peer_send(mano_net_peer_t *peer, uint32_t type,
                                 const void *data, size_t size, uint8_t channel,
                                 bool reliable, uint64_t now_ms) {
    if (peer == NULL || peer->owner == NULL || !peer->used ||
        !peer->connected || (size != 0U && data == NULL)) {
        return MANO_ERR_STATE;
    }

    if (size > MANO_NET_MAX_MESSAGE_SIZE) {
        return MANO_ERR_RANGE;
    }

    if (!reliable) {
        // The lossy burst needs no queueing: every fragment goes straight to
        // the socket, and a lost fragment sinks its whole message. Messages
        // past one fragment travel as a contiguous burst the receiver
        // reassembles through its unreliable inbox.
        if (size > MANO_NET_MAX_MESSAGE_SIZE) {
            return MANO_ERR_RANGE;
        }

        const uint16_t frag_count =
            (uint16_t)((size + MANO_NET_FRAGMENT_SIZE - 1U) /
                       MANO_NET_FRAGMENT_SIZE);

        const uint32_t base_seq = ++peer->next_unreliable_seq;

        for (uint16_t index = 0U; index < frag_count; ++index) {
            const size_t offset = (size_t)index * MANO_NET_FRAGMENT_SIZE;

            size_t payload = size - offset;

            if (payload > MANO_NET_FRAGMENT_SIZE) {
                payload = MANO_NET_FRAGMENT_SIZE;
            }

            uint8_t datagram[MANO_NET_MAX_DATAGRAM_SIZE];

            const size_t header = mano_net_wire_data(
                datagram, sizeof(datagram), channel, base_seq + (uint32_t)index,
                type, index, frag_count, (uint32_t)size);

            if (header == 0U) {
                return MANO_ERR_RANGE;
            }

            if (payload != 0U) {
                memcpy(datagram + header, (const uint8_t *)data + offset,
                       payload);
            }

            send_raw_timed(peer->owner, peer, datagram, header + payload,
                           now_ms);
        }

        return MANO_OK;
    }

    return mano_net_outbox_send(&peer->outbox[0], type, data, size);
}

size_t mano_net_peer_queued_bytes(const mano_net_peer_t *peer, size_t cap) {
    if (peer == NULL || !peer->used) {
        return 0U;
    }

    return mano_net_outbox_pending_bytes(&peer->outbox[0], cap);
}

void mano_net_peer_disconnect(mano_net_peer_t *peer) {
    if (peer == NULL || peer->owner == NULL || !peer->used) {
        return;
    }

    uint8_t datagram[MANO_NET_BASE_HEADER_SIZE];

    const size_t size = mano_net_wire_command(datagram, sizeof(datagram),
                                              MANO_NET_CMD_DISCONNECT, 0U);

    send_raw(peer->owner, peer, datagram, size);

    free_peer(peer);
    peer->owner->pending_disconnects[peer->owner->pending_disconnect_count++] =
        peer;
}

bool mano_net_peer_is_connected(const mano_net_peer_t *peer) {
    return peer != NULL && peer->used && peer->connected;
}

uint32_t mano_net_peer_remote_host(const mano_net_peer_t *peer) {
    return peer != NULL && peer->used ? peer->address.host : 0U;
}

void mano_net_peer_set_user_id(mano_net_peer_t *peer, uint32_t id) {
    if (peer != NULL) {
        peer->user_id = id;
    }
}

uint32_t mano_net_peer_user_id(const mano_net_peer_t *peer) {
    return peer != NULL ? peer->user_id : 0U;
}
