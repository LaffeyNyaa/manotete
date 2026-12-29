#ifndef MANO_APPS_COMMAND_LINE_H
#define MANO_APPS_COMMAND_LINE_H

#include <stdbool.h>

/// What a launch does before any window exists.
typedef enum mano_launch_mode {
    MANO_LAUNCH_MODE_WINDOWED = 0,
    MANO_LAUNCH_MODE_IMPORT,
    MANO_LAUNCH_MODE_MAP
} mano_launch_mode_t;

/// The parsed launch request; `argument` holds the package path of
/// `MANO_LAUNCH_MODE_IMPORT` and the map query of `MANO_LAUNCH_MODE_MAP`.
/// `argument` is owned by the caller and released with
/// `mano_command_line_clear`.
typedef struct mano_command_line {
    mano_launch_mode_t mode;
    char *argument;
    bool clear_shader_cache;
} mano_command_line_t;

/// Releases `command_line->argument` and resets the request to the windowed
/// default; NULL is a no-op.
void mano_command_line_clear(mano_command_line_t *command_line);

#endif // MANO_APPS_COMMAND_LINE_H
