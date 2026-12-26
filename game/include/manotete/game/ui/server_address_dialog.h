#ifndef MANOTETE_GAME_UI_SERVER_ADDRESS_DIALOG_H
#define MANOTETE_GAME_UI_SERVER_ADDRESS_DIALOG_H

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/state_join.h"

namespace manotete::engine::ui {
class frame;
} // namespace manotete::engine::ui

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::detail {
/// The add-server dialog's address form: its hint or error line and the submit
/// that saves the typed address.
class server_address_dialog {
  public:
    /// Draws the hint line under the address field, or the error when present.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view Join view whose error or hint text is read.
    /// @param box Rectangle the line occupies in logical pixels.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when drawing or formatting allocates.
    static void draw_add_error(engine::ui::frame &frame, const join_state &view,
                               const engine::ui::rect &box, float opacity);

    /// Saves the typed address, closing the dialog on success or recording the
    /// rejection on the view.
    /// @param game Game whose saved servers are updated.
    /// @param view Join view whose add dialog and error are updated.
    /// @throws std::bad_alloc when saving allocates.
    static void submit_address(core::game &game, join_state &view);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SERVER_ADDRESS_DIALOG_H
