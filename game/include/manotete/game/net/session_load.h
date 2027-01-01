#ifndef MANO_GAME_NET_SESSION_LOAD_H
#define MANO_GAME_NET_SESSION_LOAD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room_types.h"

/// Preloads the map's scene images and music into the room model.
void mano_session_load_map(mano_session_t *session);

/// Preloads one player's character sprites and voice into the room model.
void mano_session_load_character(mano_session_t *session,
                                 mano_play_player_t *player);

/// Registers a locally owned resource in the catalog mirror and offers it.
/// @return OK when added or refreshed, an error code otherwise.
mano_status_t mano_session_load_owned_add(mano_session_t *session,
                                          const uint8_t hash[MANO_HASH_SIZE],
                                          uint32_t size, uint8_t kind,
                                          uint32_t owner, const char *rel,
                                          size_t rel_size, const char *path,
                                          size_t path_size);

/// @return Index of the owned resource with `hash`, or -1.
int mano_session_load_owned_find_hash(const mano_session_t *session,
                                      const uint8_t hash[MANO_HASH_SIZE]);

/// @return Index of the owned resource with `rel`, or -1.
int mano_session_load_owned_find_rel(const mano_session_t *session,
                                     const char *rel, size_t rel_size);

/// Releases the owned resources of one player who left the room.
void mano_session_load_release_character(mano_session_t *session,
                                         uint32_t player_id);

/// Parses a character.json document into `out`.
mano_status_t mano_session_load_parse_character(const char *text, size_t size,
                                                mano_play_character_t *out);

/// Parses a map.json document into `out`.
mano_status_t mano_session_load_parse_map(const char *text, size_t size,
                                          mano_play_map_t *out);

/// Resolves pending map music track paths from cached resources.
void mano_session_load_resolve_music(mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_LOAD_H
