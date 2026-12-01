#pragma once

#include <vector>

#include "mano/game/core/state.h"

#include "mano/game/net/roles.h"

namespace mano::game::net {

/** Opens the new-game lobby. */
void lobby_enter_new(core::state &game);

/** Opens the join-game lobby. */
void lobby_enter_join(core::state &game);

/** The roles the local player may claim, in listing order. */
std::vector<playable_role> playable_roles(core::state &game);

/** The local player reached the role cards: a host opens its room here, and a
    client tells the server it counts as a member from now on. Safe to repeat
    every frame. */
void enter_room(core::state &game);

/** Claims a role on the running session; switching screens is up to the
    caller. */
bool claim_role(core::state &game, const playable_role &role);

/** Joins the running room as an observer, without a character. */
bool observe_room(core::state &game);

/** Validates the join form and connects to that server. */
bool start_join(core::state &game);

/** Validates the host form and starts a server to connect into. */
bool start_host(core::state &game);

/** Releases the session, the voices and the loaded assets. */
void lobby_leave(core::state &game);

} // namespace mano::game::net
