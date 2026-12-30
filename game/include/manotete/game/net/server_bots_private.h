#ifndef MANO_GAME_NET_SERVER_BOTS_PRIVATE_H
#define MANO_GAME_NET_SERVER_BOTS_PRIVATE_H

#include "manotete/engine/core/task_pool.h"
#include "manotete/game/net/server_bots.h"

/// Borrowed server data owned by `controller`.
mano_server_data_t *
mano_server_bots_private_data(mano_server_bots_t *controller);

/// Borrows the server state owning `controller`'s data.
void mano_server_bots_private_attach_state(mano_server_bots_t *controller,
                                           mano_server_state_t *state);

/// @return Borrowed server state, or NULL.
mano_server_state_t *
mano_server_bots_private_state(const mano_server_bots_t *controller);

/// Borrowed bot list owned by `controller`.
mano_server_bot_list_t *
mano_server_bots_private_list(mano_server_bots_t *controller);

/// Borrowed provider credential strings owned by `controller`.
void mano_server_bots_private_credentials(mano_server_bots_t *controller,
                                          const char **provider,
                                          const char **model, const char **key);

/// Borrowed worker pool owned by `controller`.
mano_task_pool_t *
mano_server_bots_private_tasks(mano_server_bots_t *controller);

#endif // MANO_GAME_NET_SERVER_BOTS_PRIVATE_H
