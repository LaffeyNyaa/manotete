#pragma once

#include "mano/apps/command_line.h"

namespace mano::apps {

/** Runs the windowed game until the window closes; the launch request only
    decides whether the shader cache starts clear. */
int run_windowed(const command_line &args);

} // namespace mano::apps
