#ifndef MANOTETE_GAME_NET_LOBBY_H
#define MANOTETE_GAME_NET_LOBBY_H

#include <vector>

#include "manotete/game/net/roles.h"

namespace manotete::game::core {
class game;
} // namespace manotete::game::core

namespace manotete::game::net {
/// The roles the local client can pick from: a host session publishes its own
/// catalogue, otherwise the local character library supplies them.
/// @param game Game instance whose session and character library are read.
/// @return The playable role list; a host session's catalogue is returned
///         as-is.
/// @throws std::bad_alloc when building the list allocates.
std::vector<playable_role> playable_roles(const core::game &game);
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_LOBBY_H
