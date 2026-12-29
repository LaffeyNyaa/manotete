#ifndef MANO_GAME_NET_SESSION_NET_H
#define MANO_GAME_NET_SESSION_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/roles_types.h"
#include "manotete/game/net/session.h"

/// Requests `role` as the local player's character and sends the claim once
/// the room welcome has arrived.
/// @return True when the request was accepted.
bool mano_session_request_role(mano_session_t *session,
                               const mano_playable_role_t *role);

/// Requests observer mode for the local player.
/// @return True when the request was accepted.
bool mano_session_request_observer(mano_session_t *session);

/// Resolves the pending character claim and sends `MANO_MSG_ENTER` once the
/// Welcome has arrived and the local role is known.
void mano_session_net_try_claim(mano_session_t *session);

/// @return True when the local client host is connected to the room.
bool mano_session_net_connected(const mano_session_t *session);

/// @return Monotonic ticks of the last received packet, or 0 when none.
uint64_t mano_session_net_last_receive(const mano_session_t *session);

/// Updates the transfer speed counters from `received` and `sent` bytes.
void mano_session_net_account_bytes(mano_session_t *session, uint64_t received,
                                    uint64_t sent);

#endif // MANO_GAME_NET_SESSION_NET_H
