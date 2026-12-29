#ifndef MANO_GAME_NET_LOCAL_OFFER_H
#define MANO_GAME_NET_LOCAL_OFFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/server_types.h"

typedef struct mano_session mano_session_t;
typedef struct mano_server_state mano_server_state_t;

/// Publishes one local file into the room's catalog under `owner`, verifying
/// its hash against `hash` before it counts as available.
/// @return True when the row was added or refreshed.
bool mano_local_offer_publish(mano_server_state_t *server,
                              const uint8_t hash[MANO_HASH_SIZE], uint32_t size,
                              uint8_t kind, uint32_t owner, const char *rel,
                              size_t rel_size, const char *path,
                              size_t path_size);

/// Offers every local resource of a hosting session, including any boot
/// digests, so joining peers can sync them.
void mano_local_offer_collect(mano_session_t *session,
                              mano_server_state_t *server);

#endif // MANO_GAME_NET_LOCAL_OFFER_H
