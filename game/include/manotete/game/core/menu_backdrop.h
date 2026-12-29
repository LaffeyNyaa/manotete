#ifndef MANO_GAME_CORE_MENU_BACKDROP_H
#define MANO_GAME_CORE_MENU_BACKDROP_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/hooks.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/core/text_list_types.h"

/// Owns the rotating menu recording backdrop and its random source.
typedef struct mano_menu_backdrop mano_menu_backdrop_t;

/// Creates a backdrop driven by `hooks` and the screen `router`, with its own
/// per-instance generator.
mano_menu_backdrop_t *mano_menu_backdrop_create(const mano_game_hooks_t *hooks,
                                                mano_screen_router_t *router);

/// Releases the rotation, backdrops and handle. NULL is a no-op.
void mano_menu_backdrop_destroy(mano_menu_backdrop_t *backdrop);

/// Starts the random recording that fills the main menu background, if any
/// recording is playable, and queues the short-recording cleanup.
void mano_menu_backdrop_refresh(mano_menu_backdrop_t *backdrop);

/// Advances the backdrop on every screen: audio, playback and scene switches
/// keep running until a play screen stops it. `delta` is the frame duration in
/// seconds used to approach the menu cover.
void mano_menu_backdrop_update(mano_menu_backdrop_t *backdrop, float delta);

/// Releases the backdrop and its audio when loading or a playable room takes
/// over.
void mano_menu_backdrop_stop(mano_menu_backdrop_t *backdrop);

/// Draws the main menu background behind the menu controls.
void mano_menu_backdrop_draw(mano_menu_backdrop_t *backdrop);

/// Reconciles the rotation with the recordings the library lists: gone
/// directories leave the bag and a backdrop whose recording vanished stops.
void mano_menu_backdrop_sync_library(mano_menu_backdrop_t *backdrop);

/// Runs the sweep and rescan deferred while the session recording was
/// finalizing.
void mano_menu_backdrop_update_cleanup(mano_menu_backdrop_t *backdrop);

/// Releases both backdrops before the worker pools are joined.
void mano_menu_backdrop_shutdown(mano_menu_backdrop_t *backdrop);

/// Picks one index in [0, count) from this instance's generator.
size_t mano_menu_backdrop_pick_random(mano_menu_backdrop_t *backdrop,
                                      size_t count);

bool mano_menu_backdrop_started(const mano_menu_backdrop_t *backdrop);
void mano_menu_backdrop_set_started(mano_menu_backdrop_t *backdrop, bool value);
bool mano_menu_backdrop_cleanup_pending(const mano_menu_backdrop_t *backdrop);

void mano_menu_backdrop_set_cleanup_pending(mano_menu_backdrop_t *backdrop,
                                            bool value);

const char *mano_menu_backdrop_directory(const mano_menu_backdrop_t *backdrop);

void *mano_menu_backdrop_current(const mano_menu_backdrop_t *backdrop);
void *mano_menu_backdrop_next(const mano_menu_backdrop_t *backdrop);
mano_text_list_t *mano_menu_backdrop_queue(mano_menu_backdrop_t *backdrop);
mano_text_list_t *mano_menu_backdrop_failed(mano_menu_backdrop_t *backdrop);

#endif // MANO_GAME_CORE_MENU_BACKDROP_H
