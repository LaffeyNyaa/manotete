#ifndef MANOTETE_APPS_CONSOLE_ATTACH_H
#define MANOTETE_APPS_CONSOLE_ATTACH_H

namespace manotete::apps::console {
/// Windows only: a windowed build owns no console, so this is what lets logs
/// reach the terminal and turns Ctrl+C or closing it into a quit. Call it
/// first.
void attach();

/// True once a terminal control event asked the game to quit; always false
/// where the platform has no console control handler.
bool interrupted();

/// Releases a terminal that is closing and waiting for this process; a no-op
/// where the platform has no console control handler.
void finish_shutdown();
} // namespace manotete::apps::console

#endif // MANOTETE_APPS_CONSOLE_ATTACH_H
