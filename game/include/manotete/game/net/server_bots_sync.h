#ifndef MANO_GAME_NET_SERVER_BOTS_SYNC_H
#define MANO_GAME_NET_SERVER_BOTS_SYNC_H

#include "manotete/game/net/server_bots.h"

/// Synchronizes bot voice waits and provider presence with the peer list.
void mano_server_bots_sync(mano_server_bots_t *controller,
                           const mano_server_peer_list_t *peers);

#endif // MANO_GAME_NET_SERVER_BOTS_SYNC_H
