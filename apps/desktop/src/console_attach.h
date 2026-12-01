#pragma once

namespace mano::apps::console {

/** Hands the process the terminal it was launched from, so logs reach it and
    Ctrl+C, Ctrl+Break or closing it ask the game to quit instead of killing
    it. A windowed build owns no console, which is why a launch from Explorer
    keeps the terminal silent and leaves the log file as the only output.
    Call once at the start of main(), before SDL initializes. */
void attach();

/** True once a terminal control event asked the game to quit. */
bool interrupted();

/** Ends the wait of a terminal that is currently closing. */
void finish_shutdown();

} // namespace mano::apps::console
