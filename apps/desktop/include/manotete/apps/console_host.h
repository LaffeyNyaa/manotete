#ifndef MANO_APPS_CONSOLE_HOST_H
#define MANO_APPS_CONSOLE_HOST_H

#include <stdbool.h>

/// Owns the Windows terminal handshake with the game loop. A windowed build
/// owns no console, so attach lets logs reach the terminal and turns Ctrl+C or
/// closing it into a quit; on other platforms the queries are no-ops.
typedef struct mano_console_host mano_console_host_t;

/// Creates the console host; release it with `mano_console_host_destroy`.
/// @return The new handle, or NULL on allocation failure.
mano_console_host_t *mano_console_host_create(void);

/// Releases `console`; NULL is a no-op.
void mano_console_host_destroy(mano_console_host_t *console);

/// Attaches to the parent console and installs the control handler; must run
/// before SDL initializes, because the handler pushes SDL_EVENT_QUIT.
void mano_console_host_attach(mano_console_host_t *console);

/// @return True once a terminal control event asked the game to quit; always
///         false where the platform has no control handler.
bool mano_console_host_interrupted(const mano_console_host_t *console);

/// Releases a terminal that is closing and waiting for this process; a no-op
/// where the platform has no control handler.
void mano_console_host_finish_shutdown(const mano_console_host_t *console);

#endif // MANO_APPS_CONSOLE_HOST_H
