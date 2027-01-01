#include "manotete/game/net/server_peers.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/network/stack.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_catalog.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_packet_io.h"

bool mano_server_peer_state_change_due(mano_server_peer_t *peer, uint64_t now) {
    if (peer == NULL) {
        return false;
    }

    if (now < peer->state_change_ticks ||
        now - peer->state_change_ticks < MANO_SERVER_STATE_CHANGE_INTERVAL_MS) {
        return false;
    }

    peer->state_change_ticks = now;
    return true;
}

bool mano_server_peer_offer_due(mano_server_peer_t *peer, uint64_t now) {
    if (peer == NULL) {
        return false;
    }

    /* Token bucket refilling at one offer per handshake interval, capped at
       the per-peer catalog burst limit. */
    const uint64_t period = MANO_SERVER_HANDSHAKE_TIMEOUT_MS / 10ULL;

    const uint64_t elapsed =
        now > peer->offer_ticks ? now - peer->offer_ticks : 0ULL;

    if (elapsed >= period) {
        size_t refill = (size_t)(elapsed / period);

        if (refill > MANO_SERVER_OFFER_BURST_LIMIT) {
            refill = MANO_SERVER_OFFER_BURST_LIMIT;
        }

        peer->offer_credit += refill;

        if (peer->offer_credit > MANO_SERVER_OFFER_BURST_LIMIT) {
            peer->offer_credit = MANO_SERVER_OFFER_BURST_LIMIT;
        }

        peer->offer_ticks = now;
    }

    if (peer->offer_credit == 0U) {
        return false;
    }

    --peer->offer_credit;
    return true;
}

mano_server_peer_t *mano_server_peers_add(mano_server_state_t *state,
                                          uint32_t peer_id,
                                          mano_net_peer_t *net_peer) {
    if (state == NULL) {
        return NULL;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL || data->peers.count >= MANO_MAX_PLAYERS) {
        return NULL;
    }

    MANO_NET_LIST_RESERVE(&data->peers, data->peers.count + 1U);

    if (data->peers.count >= data->peers.capacity) {
        return NULL;
    }

    mano_server_peer_t *peer = &data->peers.items[data->peers.count++];
    memset(peer, 0, sizeof(*peer));
    peer->id = peer_id;
    peer->net_peer = net_peer;
    peer->connected_ticks = mano_net_ticks();
    peer->catalog_state_seq = data->catalog_seq;
    return peer;
}

uint64_t mano_server_peers_drop(mano_server_state_t *state, uint32_t id) {
    if (state == NULL) {
        return 0ULL;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL) {
        return 0ULL;
    }

    for (size_t index = 0U; index < data->peers.count; ++index) {
        if (data->peers.items[index].id == id) {
            const uint64_t disconnect_at =
                data->peers.items[index].disconnect_at;

            mano_server_catalog_remove_owner(state, id);
            MANO_NET_LIST_REMOVE_AT(&data->peers, index);
            return disconnect_at;
        }
    }

    return 0ULL;
}

void mano_server_peers_heartbeat(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    if (now - data->last_accept_log >= MANO_SERVER_ACCEPT_LOG_INTERVAL_MS) {
        data->last_accept_log = now;
    }

    for (size_t index = 0U; index < data->peers.count; ++index) {
        mano_server_peer_t *peer = &data->peers.items[index];

        if (!peer->hello &&
            now - peer->connected_ticks >= MANO_SERVER_HANDSHAKE_TIMEOUT_MS) {
            peer->disconnect_at = now;
            continue;
        }

        if (peer->ping_sent == 0ULL ||
            now - peer->ping_sent >= MANO_SERVER_PING_INTERVAL_MS) {
            peer->ping_sent = now;
            peer->ping_token = (uint32_t)now;
            mano_message_ping_t ping;
            memset(&ping, 0, sizeof(ping));
            ping.token = peer->ping_token;

            (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_PING,
                                             &ping, sizeof(ping), false);
        }

        if (peer->disconnect_at != 0ULL && now >= peer->disconnect_at) {
            if (peer->net_peer != NULL) {
                mano_net_peer_disconnect(peer->net_peer);
            }
        }
    }
}
