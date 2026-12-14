#ifndef MANOTETE_GAME_NET_LOBBY_H
#define MANOTETE_GAME_NET_LOBBY_H

#include <vector>

#include "manotete/game/core/state.h"
#include "manotete/game/net/roles.h"

namespace manotete::game::net {
void lobby_enter_new(core::state &game);

void lobby_enter_join(core::state &game);

std::vector<playable_role> playable_roles(core::state &game);

/** The local player reached the role cards: a host opens its room here, and a
    client tells the server it counts as a member from now on. Safe to repeat
    every frame. */
void enter_room(core::state &game);

/** Switching screens is up to the caller. */
bool claim_role(core::state &game, const playable_role &role);

bool observe_room(core::state &game);

bool start_join(core::state &game);

bool start_host(core::state &game);

/** Leaves the running session and releases only what that session started: its
    voices and its room thumbnail. The menu backdrop therefore keeps its audio
    and loaded textures; the whole texture cache is cleared only once no
    backdrop is running, which is after the game's loading or play screen. */
void lobby_leave(core::state &game);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_LOBBY_H
