#ifndef MANOTETE_APPS_WINDOWED_H
#define MANOTETE_APPS_WINDOWED_H

#include "manotete/apps/command_line.h"

namespace manotete::apps {
/** Runs the windowed game until the window closes; the launch request only
    decides whether the shader cache starts clear. */
int run_windowed(const command_line &args);
} // namespace manotete::apps

#endif // MANOTETE_APPS_WINDOWED_H
