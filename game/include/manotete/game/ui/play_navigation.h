#ifndef MANOTETE_GAME_UI_PLAY_NAVIGATION_H
#define MANOTETE_GAME_UI_PLAY_NAVIGATION_H

#include "manotete/engine/ui/frame.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui {
using engine::ui::frame;

/// The play screen's own navigation: the Escape and Enter keys that close a
/// layer, drop text focus or raise the confirmation, and the confirmation that
/// guards returning to the menu.
class play_navigation {
  public:
    /// Whether a layer of the shell covers the play screen, so its keys belong
    /// to that layer instead — an admin overlay or an open native dialog.
    /// @param game Game services supplying state, settings and engine handles.
    /// @return True when a covering layer is visible.
    static bool overlay_visible(const core::game &game);

    /// Closes every play layer and raises the return confirmation.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    static void open_return_confirmation(core::game &game, frame &frame);

    /// Paints the confirmation while it fades in or out, and leaves the game
    /// once the player confirms.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param interactive True when the confirmation takes presses.
    /// @throws std::bad_alloc when drawing allocates cached text.
    static void draw_return_confirmation(core::game &game, frame &frame,
                                         bool interactive);

    /// Drops both the widget focus and the text focus, so a layer that opens or
    /// closes never leaves a caret behind.
    /// @param frame Current UI frame whose surface draws the widgets.
    static void clear_text_focus(frame &frame);

    /// Handles the play screen's keys: Escape closes the confirmation first,
    /// then focus, then the top layer; Enter inside the confirmation leaves the
    /// game.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param blocked True when a covering layer already owns the keys.
    static void handle_keys(core::game &game, frame &frame, bool blocked);

  private:
    static bool consume_enter(frame &frame);
    static void leave_play(core::game &game);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_NAVIGATION_H
