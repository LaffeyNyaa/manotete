#ifndef MANO_GAME_NET_SERVER_PEERS_H
#define MANO_GAME_NET_SERVER_PEERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/network/stack.h"
#include "manotete/game/net/server_state.h"

/// @return True when `peer` may publish a room-wide state change now, and
/// records `now` as the last accepted change.
bool mano_server_peer_state_change_due(mano_server_peer_t *peer, uint64_t now);

/// @return True when `peer`'s offer token bucket grants another offer now,
/// refilling the burst based on elapsed time.
bool mano_server_peer_offer_due(mano_server_peer_t *peer, uint64_t now);

/// Drops peers that never completed the Hello handshake within the timeout,
/// and sends heartbeats to connected peers.
void mano_server_peers_heartbeat(mano_server_state_t *state);

/// Adds a newly accepted connection and returns its borrowed peer, or NULL.
mano_server_peer_t *mano_server_peers_add(mano_server_state_t *state,
                                          uint32_t peer_id,
                                          mano_net_peer_t *net_peer);

/// Removes the peer with `id` and returns its stored disconnect grace deadline.
uint64_t mano_server_peers_drop(mano_server_state_t *state, uint32_t id);

#endif // MANO_GAME_NET_SERVER_PEERS_H
