#include "manotete/engine/network/host.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/network/stack.h"

static const size_t MAX_PACKET_PAYLOAD = 4U * 1024U * 1024U;

// One channel for room traffic and one for bulk resource sync; reliable data
// on each travels independently, so a transfer never holds a chat line behind
// it.
static const uint8_t CHANNEL_COUNT = 2U;

// The id a caller knows travels with the peer it belongs to; 0 stays reserved
// for "no id assigned", so the counter skips it on a wrap.
struct mano_host {
    mano_net_host_t *net;
    bool is_server;
    bool connected;
    uint32_t next_peer_id;
};

typedef struct {
    mano_host_t *host;
    mano_event_fn_t on_event;
    void *user;
} mano_poll_context_t;

static uint32_t peer_id_of(const mano_net_peer_t *peer) {
    return mano_net_peer_user_id(peer);
}

static mano_net_peer_t *find_peer(const mano_host_t *host, uint32_t peer_id) {
    if (host == NULL || host->net == NULL || peer_id == 0U) {
        return NULL;
    }

    const size_t count = mano_net_host_peer_count(host->net);

    for (size_t index = 0U; index < count; ++index) {
        mano_net_peer_t *peer = mano_net_host_peer(host->net, index);

        if (mano_net_peer_is_connected(peer) && peer_id_of(peer) == peer_id) {
            return peer;
        }
    }

    return NULL;
}

static void on_net_event(void *user, const mano_net_event_t *event) {
    mano_poll_context_t *context = user;
    mano_host_t *host = context->host;

    uint32_t peer_id = mano_net_peer_user_id(event->peer);
    mano_event_kind_t kind;

    switch (event->kind) {
    case MANO_NET_EVENT_CONNECTED:
        if (host->is_server) {
            // Peer ids are handed out here rather than by the transport; the
            // id stays a number instead of being squeezed into a pointer.
            ++host->next_peer_id;

            if (host->next_peer_id == 0U) {
                ++host->next_peer_id;
            }

            peer_id = host->next_peer_id;
            mano_net_peer_set_user_id(event->peer, peer_id);
        } else {
            host->connected = true;
            peer_id = 1U;
        }

        kind = MANO_EVENT_CONNECTED;

        break;

    case MANO_NET_EVENT_DISCONNECTED:
        mano_net_peer_set_user_id(event->peer, 0U);
        kind = MANO_EVENT_DISCONNECTED;

        break;

    case MANO_NET_EVENT_RECEIVE:
        kind = MANO_EVENT_RECEIVE;

        break;

    case MANO_NET_EVENT_CONNECT_FAILED:
    default:
        // A client that never finished a connection lost it before it
        // existed, so the same event reports a failed join.
        kind = !host->connected ? MANO_EVENT_CONNECT_FAILED
                                : MANO_EVENT_DISCONNECTED;

        break;
    }

    if (kind == MANO_EVENT_RECEIVE) {
        context->on_event(kind, peer_id, event->type, event->data, event->size,
                          context->user);

        return;
    }

    context->on_event(kind, peer_id, 0U, NULL, 0U, context->user);

    // A callback is free to destroy the host it was called for; the destroyed
    // flag makes every later access below a safe no-op.
    if (host->net == NULL) {
        context->host = NULL;
    }
}

mano_host_t *mano_host_create(void) {
    mano_host_t *host = calloc(1U, sizeof(*host));
    return host;
}

void mano_host_destroy(mano_host_t *host) {
    if (host == NULL) {
        return;
    }

    mano_net_host_destroy(host->net);
    host->net = NULL;
    free(host);
}

mano_status_t mano_host_listen(mano_host_t *host, mano_listen_limits_t limits,
                               bool *listening) {
    if (host == NULL || listening == NULL) {
        return MANO_ERR_INVALID;
    }

    *listening = false;

    if (host->net != NULL || limits.max_clients == 0U) {
        return MANO_OK;
    }

    // Two slots beyond the clients a room serves keep handshakes in flight
    // from crowding out established peers.
    host->net = mano_net_host_create(limits.max_clients + 2U);

    if (host->net == NULL) {
        return MANO_ERR_ALLOC;
    }

    const mano_status_t status = mano_net_host_listen(host->net, limits.port);

    if (status != MANO_OK) {
        mano_net_host_destroy(host->net);
        host->net = NULL;
        return status;
    }

    host->is_server = true;
    host->connected = true;
    *listening = true;

    return MANO_OK;
}

mano_status_t mano_host_connect(mano_host_t *host, const char *remote_address,
                                size_t remote_address_size, uint16_t port,
                                bool *connecting) {
    if (host == NULL || connecting == NULL || remote_address == NULL) {
        return MANO_ERR_INVALID;
    }

    *connecting = false;

    if (host->net != NULL || remote_address_size == 0U || port == 0U) {
        return MANO_OK;
    }

    if (remote_address_size == SIZE_MAX) {
        return MANO_ERR_INVALID;
    }

    host->net = mano_net_host_create(1U);

    if (host->net == NULL) {
        return MANO_ERR_ALLOC;
    }

    const mano_status_t status = mano_net_host_connect(
        host->net, remote_address, remote_address_size, port);

    if (status != MANO_OK) {
        mano_net_host_destroy(host->net);
        host->net = NULL;
        return status;
    }

    mano_net_peer_set_user_id(mano_net_host_peer(host->net, 0U), 1U);
    host->is_server = false;
    host->connected = false;
    *connecting = true;

    return MANO_OK;
}

void mano_host_poll(mano_host_t *host, mano_event_fn_t on_event, void *user) {
    if (host == NULL || host->net == NULL) {
        return;
    }

    mano_poll_context_t context = {host, on_event, user};

    mano_net_host_poll(host->net, SDL_GetTicks(), on_net_event, &context);
    mano_host_flush(host);
}

void mano_host_flush(mano_host_t *host) {
    if (host == NULL || host->net == NULL) {
        return;
    }

    mano_net_host_flush(host->net, SDL_GetTicks());
}

mano_status_t mano_host_send(mano_host_t *host, mano_message_target_t target,
                             const void *data, size_t size, uint32_t channel,
                             bool *sent) {
    if (host == NULL || sent == NULL) {
        return MANO_ERR_INVALID;
    }

    *sent = false;

    if (size > MAX_PACKET_PAYLOAD || (size > 0U && data == NULL) ||
        channel >= CHANNEL_COUNT) {
        return MANO_ERR_INVALID;
    }

    mano_net_peer_t *peer = find_peer(host, target.peer);

    if (peer == NULL) {
        return MANO_OK;
    }

    const mano_status_t status = mano_net_peer_send(
        peer, target.type, data, size, (uint8_t)channel, true, SDL_GetTicks());

    if (status != MANO_OK) {
        return status;
    }

    *sent = true;

    return MANO_OK;
}

size_t mano_host_queued_bytes(const mano_host_t *host,
                              mano_queue_probe_t probe) {
    const mano_net_peer_t *peer = find_peer(host, probe.peer);

    if (peer == NULL) {
        return 0U;
    }

    // Reliable data already on the wire counts first: it occupies the window,
    // so the queue behind it is what a bulk sender still has room to fill.
    return mano_net_peer_queued_bytes(peer, probe.cap);
}

void mano_host_disconnect(mano_host_t *host, uint32_t peer) {
    mano_net_peer_t *target = find_peer(host, peer);

    if (target != NULL) {
        mano_net_peer_disconnect(target);
    }
}

bool mano_host_peer_is_local(const mano_host_t *host, uint32_t peer) {
    const mano_net_peer_t *target = find_peer(host, peer);

    if (target == NULL) {
        return false;
    }

    // The address is read as a number, not as text: a textual prefix test
    // both depends on a formatter and lets a name such as "127.evil" pass.
    // These hosts are built IPv4-only, so the 32-bit field is the whole
    // story; IPv6 loopback never reaches this code because no such host is
    // created.
    return (mano_net_peer_remote_host(target) >> 24U) == 127U;
}

void mano_host_disconnect_all(mano_host_t *host) {
    if (host == NULL || host->net == NULL) {
        return;
    }

    const size_t count = mano_net_host_peer_count(host->net);

    for (size_t index = 0U; index < count; ++index) {
        mano_net_peer_t *peer = mano_net_host_peer(host->net, index);

        if (mano_net_peer_is_connected(peer)) {
            mano_net_peer_disconnect(peer);
        }
    }
}
