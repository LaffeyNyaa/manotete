#ifndef MANOTETE_GAME_UI_ERROR_REPORT_H
#define MANOTETE_GAME_UI_ERROR_REPORT_H

#include <string>

namespace manotete::game::core {
struct state;
}

namespace manotete::game::ui {
/** Shows the shared error dialog. A dialog still on screen keeps the text the
    player has not read yet and the new message is dropped; one that is only
    fading out queues the message, which opens once the panel has fully closed,
    because rewriting a visible panel hides the failure it was reporting. */
void show_error(core::state &game, std::string title, std::string message);

/** Drains the filesystem failures the engine recorded this frame into the
    shared error dialog, with the same admission rules as `show_error`: the
    visible dialog drops them, one still fading out lets them wait behind it.
    Every failure was already logged where it happened. */
void pump_file_failures(core::state &game);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ERROR_REPORT_H
