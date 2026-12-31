#ifndef MANO_APPS_COMMAND_LINE_TYPES_H
#define MANO_APPS_COMMAND_LINE_TYPES_H

#include <stdbool.h>

/// What a launch does before any window exists.
typedef enum mano_launch_mode {
    MANO_LAUNCH_MODE_WINDOWED = 0,
    MANO_LAUNCH_MODE_IMPORT,
    MANO_LAUNCH_MODE_MAP
} mano_launch_mode_t;

/// The parsed launch request; `argument` holds the package path of
/// `MANO_LAUNCH_MODE_IMPORT` and the map query of `MANO_LAUNCH_MODE_MAP`.
/// `clear_cache` asks the windowed launch to clear the regenerable startup
/// caches before the first compile and font bake. `argument` is owned by the
/// caller and released with `mano_command_line_clear`.
typedef struct mano_command_line {
    mano_launch_mode_t mode;
    char *argument;
    bool clear_cache;
} mano_command_line_t;

#endif // MANO_APPS_COMMAND_LINE_TYPES_H
