#ifndef MANO_GAME_NET_SERVER_RESOURCE_READ_H
#define MANO_GAME_NET_SERVER_RESOURCE_READ_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/server_state.h"

/// Queues a cached file re-verification for `hash` before the room streams it.
/// @return OK when the read was submitted or already verified.
mano_status_t mano_server_read_submit(mano_server_state_t *state,
                                      uint32_t peer_id,
                                      const uint8_t hash[MANO_HASH_SIZE],
                                      const char *rel, size_t rel_size,
                                      const char *path, size_t path_size);

/// Applies completed verifications and starts their chunked transfers.
void mano_server_read_collect(mano_server_state_t *state);

#endif // MANO_GAME_NET_SERVER_RESOURCE_READ_H
