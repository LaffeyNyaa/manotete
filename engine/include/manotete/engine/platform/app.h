#ifndef MANO_ENGINE_PLATFORM_APP_H
#define MANO_ENGINE_PLATFORM_APP_H

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/app_types.h"

/// Owns the SDL window, its graphics context and the main loop. The handle is
/// opaque and releases everything it created.
typedef struct mano_app mano_app_t;

/// Initializes SDL video and events, creates the window and, off Windows,
/// the pinned OpenGL context.
/// @param config Window settings; may be NULL, which uses the defaults.
/// @param out Receives the handle only on success; the caller releases it with
/// `mano_app_destroy`.
/// @return OK, ERR_INVALID for a NULL out parameter, ERR_IO when SDL or the
/// window cannot be created, or ERR_ALLOC.
mano_status_t mano_app_create(const mano_app_config_t *config,
                              mano_app_t **out);

/// Stops the loop if it still runs, then releases the graphics context, the
/// window and SDL; NULL is a no-op.
void mano_app_destroy(mano_app_t *app);

/// Runs the poll, update and draw loop until `stop` is called or the window is
/// closed.
/// @param callbacks Called in that order; may be NULL, which leaves the loop
/// running with no work per frame.
void mano_app_run(mano_app_t *app, const mano_app_callbacks_t *callbacks);

/// Asks the running loop to return after the current frame; an idle handle is
/// unaffected.
void mano_app_stop(mano_app_t *app);

/// @return The window the handle owns, or NULL for a NULL handle; borrowed and
/// released by the handle.
SDL_Window *mano_app_window(const mano_app_t *app);

#endif // MANO_ENGINE_PLATFORM_APP_H
