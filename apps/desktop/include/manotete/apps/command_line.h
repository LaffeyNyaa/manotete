#ifndef MANO_APPS_COMMAND_LINE_H
#define MANO_APPS_COMMAND_LINE_H

#include "manotete/apps/command_line_types.h"

/// Releases `command_line->argument` and resets the request to the windowed
/// default; NULL is a no-op.
void mano_command_line_clear(mano_command_line_t *command_line);

#endif // MANO_APPS_COMMAND_LINE_H
