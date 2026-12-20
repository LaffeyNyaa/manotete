#ifndef MANOTETE_GAME_NET_SERVER_STANDING_H
#define MANOTETE_GAME_NET_SERVER_STANDING_H

#include <cstdint>
#include <span>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_state.h"

namespace manotete::game::net {
/// Every presence the room lets stand, in the shape the shared standing rules
/// read: an in-game peer still holding a slot, the room-owned presence of an
/// unclaimed unique role, and every computer player standing in the room. A
/// computer player holds its character's place as a group anchor and counts
/// against the group cap like anybody else, but never carries a follow
/// pointer, so players group with it and it never groups with them. The view
/// borrows the room's own standing buffer and lasts until the next call.
[[nodiscard]] std::span<const message_player>
standing_room(server_state &state);

/// Puts `moving` into the group `target` belongs to and reports whether the
/// join was accepted. The written pointer is the group's anchor rather than the
/// target the client named, so the one-hop lookup both sides run lands on the
/// same presence however the menu was clicked, and the members `moving` itself
/// anchored are handed to one of themselves instead of following it away.
[[nodiscard]] bool standing_join(server_state &state, server_peer &moving,
                                 const message_player &target);

/// Takes `departing` out of the group it stood in and re-keys the members it
/// anchored onto one of themselves, so a group survives the loss of any member
/// by move, teleport, disconnect, kick or a role claim instead of scattering
/// them. `departing` is that presence's record as it stood before it left.
void standing_leave(server_state &state, const message_player &departing);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_SERVER_STANDING_H
