#ifndef MANO_GAME_NET_LOBBY_H
#define MANO_GAME_NET_LOBBY_H

#include <stddef.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/roles_types.h"

/// The roles `game` can pick from: a host session publishes its own catalogue,
/// otherwise the local character library supplies them.
/// @param game Borrowed game instance whose session and library are read.
/// @return Owned list of roles; caller releases with
/// `mano_playable_role_list_destroy`.
mano_playable_role_list_t mano_playable_roles(const void *game);

/// Releases the owned texts of `role` and clears it; NULL is a no-op.
void mano_playable_role_destroy(mano_playable_role_t *role);

/// Releases a role list and all texts and buffers it owns.
void mano_playable_role_list_destroy(mano_playable_role_list_t *list);

#endif // MANO_GAME_NET_LOBBY_H
