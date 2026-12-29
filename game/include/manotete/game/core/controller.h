#ifndef MANO_GAME_CORE_CONTROLLER_H
#define MANO_GAME_CORE_CONTROLLER_H

#include <stdbool.h>

#include <SDL3/SDL.h>

#include "manotete/engine/platform/app.h"
#include "manotete/game/core/game.h"

/// The whole game module: menus, editors, lobby, networking and play.
/// The handle owns one `mano_game_t` configured with the engine services.
typedef struct mano_controller mano_controller_t;

/// Wires the engine services into the game and loads the saved state.
/// @param source External engine services owned by the app.
/// @return The new handle, or NULL when `source` is NULL, has no UI context,
///         startup I/O fails, or memory runs out.
mano_controller_t *mano_controller_create(const mano_game_config_t *source);

/// Shuts down the game and releases the handle. NULL is a no-op.
void mano_controller_destroy(mano_controller_t *controller);

/// Forwards one SDL event to the game.
void mano_controller_handle_event(mano_controller_t *controller,
                                  const SDL_Event *event);

/// Steps one frame; `window` carries dp and pixel sizes together, the same
/// block `mano_controller_draw` receives.
void mano_controller_update(mano_controller_t *controller,
                            const mano_app_frame_t *window);

/// Renders one frame.
void mano_controller_draw(mano_controller_t *controller,
                          const mano_app_frame_t *frame);

/// @return Borrowed game handle owned by `controller`.
mano_game_t *mano_controller_game(mano_controller_t *controller);

#endif // MANO_GAME_CORE_CONTROLLER_H
