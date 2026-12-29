#ifndef MANO_GAME_NET_SERVER_BOTS_PRIVATE_H
#define MANO_GAME_NET_SERVER_BOTS_PRIVATE_H

#include "manotete/game/net/server_bots.h"

/// Borrowed server data owned by `controller`.
mano_server_data_t *
mano_server_bots_private_data(mano_server_bots_t *controller);

/// Borrowed bot list owned by `controller`.
mano_server_bot_list_t *
mano_server_bots_private_list(mano_server_bots_t *controller);

/// Borrowed provider credential strings owned by `controller`.
void mano_server_bots_private_credentials(mano_server_bots_t *controller,
                                          const char **provider,
                                          const char **model, const char **key);

#endif // MANO_GAME_NET_SERVER_BOTS_PRIVATE_H
