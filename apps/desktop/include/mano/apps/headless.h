#pragma once

#include "mano/apps/command_line.h"

namespace mano::apps {

/** A headless run reports through the log and its exit code, but still needs
    SDL's event queue: a terminal control event arrives as SDL_EVENT_QUIT. */
int run_headless(const command_line &args);

} // namespace mano::apps
