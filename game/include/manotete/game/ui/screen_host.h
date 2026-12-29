#ifndef MANO_GAME_UI_SCREEN_HOST_H
#define MANO_GAME_UI_SCREEN_HOST_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/ui/screen_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_screen_host mano_screen_host_t;

/// Creates the screen host bound to `owner`; release with
/// `mano_screen_host_destroy`.
mano_screen_host_t *mano_screen_host_create(mano_game_t *owner);

/// Releases `host` and every path list it owns; NULL is a no-op.
void mano_screen_host_destroy(mano_screen_host_t *host);

/// @return The game the host draws for.
mano_game_t *mano_screen_host_owner(const mano_screen_host_t *host);

/// @return The mutable list of paths that must be in VRAM before the pending
/// screen fades in; the host owns its storage.
mano_text_list_t *mano_screen_host_transition_assets(mano_screen_host_t *host);

/// @return The cache key of a stored asset path: an absolute path passes
/// through unchanged, a relative one joins the user directory. The caller
/// frees the returned text.
mano_text_result_t
mano_screen_host_screen_asset_path(const mano_screen_host_t *host,
                                   const char *path, size_t path_size);

/// Resolves an asset path stored relative to the user directory into the
/// absolute cache key; the returned text is borrowed from the host and stays
/// valid until the next resolve or the host is destroyed.
const char *mano_screen_host_resolve_asset_path(const mano_screen_host_t *host,
                                                const char *relative,
                                                size_t relative_size);

/// The texture of an asset path relative to the game data root; its texture
/// is empty until the worker finished decoding it.
mano_image_t mano_screen_host_load_image(const mano_screen_host_t *host,
                                         const char *relative,
                                         size_t relative_size);

/// Requests the screen's textures and reports when all have settled.
bool mano_screen_host_screen_assets_ready(const mano_screen_host_t *host,
                                          mano_screen_t target);

/// The same check for a list that persists between frames: `paths` and
/// `revision` cache the screen's texture paths until a package import changes
/// the data.
bool mano_screen_host_screen_assets_ready_cached(const mano_screen_host_t *host,
                                                 mano_screen_t target,
                                                 mano_text_list_t *paths,
                                                 size_t *revision);

/// Requests these stored paths and reports when all have settled.
bool mano_screen_host_paths_ready(const mano_screen_host_t *host,
                                  const mano_text_list_t *paths);

/// Releases cached textures for the screen left behind and resets its view.
void mano_screen_host_release_screen_assets(const mano_screen_host_t *host,
                                            mano_screen_t from);

/// Draws the main menu's button columns and repository link.
void mano_screen_host_draw_menu(const mano_screen_host_t *host);

/// Draws the About page's license list and document pane.
void mano_screen_host_draw_about(const mano_screen_host_t *host);

/// Shows the shared error dialog under the admission rules: a visible dialog
/// keeps its text, one fading out queues the message, and anything beyond the
/// capacity is dropped.
void mano_screen_host_show_error(const mano_screen_host_t *host,
                                 const char *title, size_t title_size,
                                 const char *message, size_t message_size);

/// Draws the settings screen. Implemented by game-ui-misc.
void mano_screen_host_draw_settings(const mano_screen_host_t *host);

/// Draws the shared blocking overlays and error dialogs. Implemented by
/// game-ui-misc.
void mano_screen_host_draw_overlays(const mano_screen_host_t *host);

/// Pumps deferred file-failure reports into the shared error dialog.
/// Implemented by game-ui-misc.
void mano_screen_host_pump_file_failures(const mano_screen_host_t *host);

/// Reports the current import/export result through the shared dialog.
/// Implemented by game-ui-misc.
void mano_screen_host_report_result(const mano_screen_host_t *host);

#endif // MANO_GAME_UI_SCREEN_HOST_H
