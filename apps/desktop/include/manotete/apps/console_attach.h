#ifndef MANOTETE_APPS_CONSOLE_ATTACH_H
#define MANOTETE_APPS_CONSOLE_ATTACH_H

namespace manotete::apps::console {
/** A windowed build owns no console; this is what lets logs reach the
    terminal and turns Ctrl+C or closing it into a quit. Call it first. */
void attach();

/** True once a terminal control event asked the game to quit. */
bool interrupted();

/** Releases a terminal that is closing and waiting for this process. */
void finish_shutdown();
} // namespace manotete::apps::console

#endif // MANOTETE_APPS_CONSOLE_ATTACH_H
