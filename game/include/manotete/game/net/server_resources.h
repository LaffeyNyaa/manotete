#ifndef MANO_GAME_NET_SERVER_RESOURCES_H
#define MANO_GAME_NET_SERVER_RESOURCES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/server_state.h"

/// @return Borrowed resource matching `hash`, or NULL.
mano_server_resource_t *
mano_server_resource_find(mano_server_data_t *data,
                          const uint8_t hash[MANO_HASH_SIZE]);

/// Releases a partial upload buffer and clears its provider reservation.
void mano_server_resource_drop_incoming(mano_server_resource_t *resource);

/// @return OK when any catalog row still names `hash`.
mano_status_t
mano_server_resource_referenced(const mano_server_data_t *data,
                                const uint8_t hash[MANO_HASH_SIZE]);

#endif // MANO_GAME_NET_SERVER_RESOURCES_H
