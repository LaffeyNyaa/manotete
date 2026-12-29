#ifndef MANO_GAME_NET_PROTOCOL_ROOM_H
#define MANO_GAME_NET_PROTOCOL_ROOM_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/protocol_room_types.h"

/// Wire sentinel for a member that stands in no scene.
#define MANO_NO_SCENE_WIRE (-1)

/// @return True when a fixed `hello.game_version` equals `expected` in full.
bool mano_game_version_matches(const char *game_version,
                               size_t game_version_size, const char *expected,
                               size_t expected_size);

#endif // MANO_GAME_NET_PROTOCOL_ROOM_H
