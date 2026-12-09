#pragma once

#include "manotete/apps/command_line.h"

namespace manotete::apps {

/** A headless run reports through the log and its exit code, but still needs
    SDL's event queue: a terminal control event arrives as SDL_EVENT_QUIT. */
int run_headless(const command_line &args);

} // namespace manotete::apps
