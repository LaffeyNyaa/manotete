#ifndef MANO_APPS_LAUNCHER_H
#define MANO_APPS_LAUNCHER_H

#include <stdbool.h>

#include "manotete/apps/command_line.h"
#include "manotete/apps/console_host.h"

// Forward declarations for engine handles owned by the caller.
typedef struct mano_app mano_app_t;
typedef struct mano_renderer mano_renderer_t;
typedef struct mano_context mano_context_t;

/// Starts and drives one run mode, consulting the console handshake for control
/// events that arrived before SDL's event queue existed.
typedef struct mano_launcher mano_launcher_t;

/// @param console Console handshake owned by the caller for the whole run.
/// @param migrated Whether this launch performed the old-data migration.
/// @return The new handle, or NULL on allocation failure.
mano_launcher_t *mano_launcher_create(mano_console_host_t *console,
                                      bool migrated);

/// Releases `launcher`; NULL is a no-op.
void mano_launcher_destroy(mano_launcher_t *launcher);

/// Runs the windowed game until the window closes; the launch request only
/// decides whether the startup caches start clear.
/// @return One of `mano_exit_code_t`, logging any failure.
int mano_launcher_run_windowed(const mano_launcher_t *launcher,
                               const mano_command_line_t *args);

/// Runs an import or a headless server, still polling SDL's event queue so a
/// terminal control event arrives as SDL_EVENT_QUIT.
/// @return One of `mano_exit_code_t`.
int mano_launcher_run_headless(const mano_launcher_t *launcher,
                               const mano_command_line_t *args);

/// Holds the transition black until the shader warm-up and glyph prebake
/// finish, so nothing pops in late.
/// @param migrated Whether this launch performed the old-data migration.
/// @return False when the window closed meanwhile.
bool mano_launcher_run_loading_splash(mano_app_t *app, mano_renderer_t *gpu,
                                      mano_context_t *ui, bool migrated);

#endif // MANO_APPS_LAUNCHER_H
