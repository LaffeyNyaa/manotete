#ifndef MANO_GAME_NET_SESSION_LOAD_MAP_H
#define MANO_GAME_NET_SESSION_LOAD_MAP_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/room_types.h"

/// Loads one map scene from its JSON object text.
void mano_session_load_map_scene(mano_session_t *session, const char *text,
                                 size_t size);

/// Loads the map's scene list from its JSON array text.
void mano_session_load_map_scenes(mano_session_t *session, const char *text,
                                  size_t size);

/// Loads one map music track from its JSON object text.
void mano_session_load_map_music(mano_session_t *session, const char *text,
                                 size_t size);

/// Loads the map's music list from its JSON array text.
void mano_session_load_map_musics(mano_session_t *session, const char *text,
                                  size_t size);

/// @return OK when the map and every required scene image are available.
mano_status_t mano_session_map_load(mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_LOAD_MAP_H
