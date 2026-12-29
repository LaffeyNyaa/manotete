#ifndef MANO_GAME_NET_SESSION_LOAD_OWNED_H
#define MANO_GAME_NET_SESSION_LOAD_OWNED_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session.h"

/// Registers a local resource, replacing a previous row for the same digest.
/// @return True when added or refreshed, false on invalid path or allocation.
bool mano_session_owned_add(mano_session_t *session,
                            const uint8_t hash[MANO_HASH_SIZE], uint32_t size,
                            uint8_t kind, uint32_t owner, const char *rel,
                            size_t rel_size, const char *path,
                            size_t path_size);

/// @return Index of the owned row carrying `hash`, or -1.
int mano_session_owned_find_hash(const mano_session_t *session,
                                 const uint8_t hash[MANO_HASH_SIZE]);

/// @return Index of the owned row with `rel`, or -1.
int mano_session_owned_find_rel(const mano_session_t *session, const char *rel,
                                size_t rel_size);

/// Releases owned rows belonging only to `player_id`.
void mano_session_owned_release(mano_session_t *session, uint32_t player_id);

#endif // MANO_GAME_NET_SESSION_LOAD_OWNED_H
