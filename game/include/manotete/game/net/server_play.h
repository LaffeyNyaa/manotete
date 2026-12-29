#ifndef MANO_GAME_NET_SERVER_PLAY_H
#define MANO_GAME_NET_SERVER_PLAY_H

#include "manotete/game/net/server_state.h"

/// Rebuilds the room's player list from entered peers and bots, applying the
/// server's standing group and spawn rules.
void mano_server_play_sync_room(mano_server_state_t *state);

/// Restores joined peers' presence in the room after a catalog refresh.
void mano_server_play_restore_roles(mano_server_state_t *state);

#endif // MANO_GAME_NET_SERVER_PLAY_H
