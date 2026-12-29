#ifndef MANO_GAME_NET_SESSION_RESOURCES_H
#define MANO_GAME_NET_SESSION_RESOURCES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session.h"

/// Queues an upload offer for a local resource and sends up to the in-flight
/// limit on the next frame.
bool mano_session_resources_enqueue_offer(mano_session_t *session,
                                          const char *rel, size_t rel_size,
                                          const char *path, size_t path_size,
                                          uint8_t kind, uint32_t owner,
                                          const uint8_t hash[MANO_HASH_SIZE],
                                          uint32_t size);

/// Offers the local player's character files to the room.
void mano_session_resources_offer_character(mano_session_t *session);

/// Offers the local map files when hosting and only one map exists locally.
void mano_session_resources_offer_map(mano_session_t *session);

/// Offers prepared local resources before connecting as a client.
void mano_session_resources_offer_prepared(mano_session_t *session);

/// Sends queued offers and upload chunks for this frame.
void mano_session_resources_update(mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_RESOURCES_H
