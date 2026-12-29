#ifndef MANO_GAME_NET_SERVER_RESOURCES_DOWNLOADS_H
#define MANO_GAME_NET_SERVER_RESOURCES_DOWNLOADS_H

#include "manotete/game/net/server_state.h"

/// Streams queued resource chunks to all peers within the frame budget.
void mano_server_update_downloads(mano_server_state_t *state);

#endif // MANO_GAME_NET_SERVER_RESOURCES_DOWNLOADS_H
