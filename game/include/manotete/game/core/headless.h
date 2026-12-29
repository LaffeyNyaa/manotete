#ifndef MANO_GAME_CORE_HEADLESS_H
#define MANO_GAME_CORE_HEADLESS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/game.h"

/// Creates the bare game a headless run owns: nothing but the user data, the
/// saved options and the language, with no window, renderer, interface, audio
/// device or inference module. The caller releases it with `mano_game_destroy`.
mano_game_t *mano_headless_state_create(void);

/// A room served from the saved new-game options without a local client, so
/// this machine only hosts and never plays: no window, renderer, interface or
/// audio device is created.
typedef struct mano_headless_server mano_headless_server_t;

/// Creates a bare headless server owning its own minimal game state.
/// @return The new handle, or NULL on allocation failure.
mano_headless_server_t *mano_headless_server_create(void);

/// Releases the server and its room. NULL is a no-op.
void mano_headless_server_destroy(mano_headless_server_t *server);

/// Resolves the saved options and the requested map, then starts the room.
/// @param server Server to open.
/// @param map_query Borrowed display name or id of the map to host.
/// @param map_query_size Byte count of `map_query`.
/// @return False after logging the localized reason when it cannot start.
bool mano_headless_server_open(mano_headless_server_t *server,
                               const char *map_query, size_t map_query_size);

/// Advances the room by one frame.
/// @return False once it closed or a quit arrived.
bool mano_headless_server_tick(mano_headless_server_t *server);

/// @return True when the room stopped on an error instead of a quit request.
bool mano_headless_server_failed(const mano_headless_server_t *server);

#endif // MANO_GAME_CORE_HEADLESS_H
