#ifndef MANO_APPS_GAME_WIRING_H
#define MANO_APPS_GAME_WIRING_H

#include <stdbool.h>

typedef struct mano_game mano_game_t;
typedef struct mano_game_wiring mano_game_wiring_t;

/// Creates the app-side hosts, view state and hooks for `game` and installs
/// them on `game`. The wiring must outlive `mano_game_destroy`.
/// @return The new wiring handle, or NULL on allocation failure.
mano_game_wiring_t *mano_game_wiring_create(mano_game_t *game);

/// Advances the session, play driver and active play room for this frame.
void mano_game_wiring_update_session(mano_game_wiring_t *wiring);

/// Releases the hosts and view state owned by the wiring.
void mano_game_wiring_destroy(mano_game_wiring_t *wiring);

#endif // MANO_APPS_GAME_WIRING_H
