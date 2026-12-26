#ifndef MANOTETE_GAME_UI_SERVER_LIST_PAGE_H
#define MANOTETE_GAME_UI_SERVER_LIST_PAGE_H

#include <array>
#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/action_group.h"
#include "manotete/game/ui/lobby_list_internal_types.h"
#include "manotete/game/ui/state_join.h"

namespace manotete::engine::ui {
class frame;
} // namespace manotete::engine::ui

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::detail {
/// The join screen's saved-server list: its toolbar actions, the add and delete
/// dialogs they open, and one row's paint.
class server_list_page {
  public:
    /// The four toolbar labels in draw order.
    /// @return Localized labels of the add, refresh, delete and join actions.
    static std::array<std::string_view, 4> toolbar_labels();

    /// Clears the address field and opens the add dialog.
    /// @param view Join view whose add state is updated.
    static void open_add_dialog(join_state &view);

    /// Opens the confirmation that deletes the selected server.
    /// @param game Game whose saved servers are read.
    /// @param view Join view whose delete state is updated.
    /// @throws std::bad_alloc when the confirmation text is formatted.
    static void open_delete_dialog(core::game &game, join_state &view);

    /// Joins the selected server unless its protocol is incompatible.
    /// @param game Game whose session is opened.
    /// @param view Join view whose selection is read.
    /// @throws std::bad_alloc when the join request allocates.
    static void join_selected(core::game &game, join_state &view);

    /// Draws the four actions in one equal-width band above the list.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param area Screen rectangle in logical pixels.
    /// @param group Read-only action_group borrowed for the call.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @param interactive True to enable interactive; false to leave it off.
    /// @throws std::exception when a called operation fails or allocates.
    static void draw_toolbar(core::game &game, const engine::ui::rect &area,
                             const action_group &group, float opacity,
                             bool interactive);

    /// Paints one server row and reports whether it was pressed.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param labels Texts the row shows.
    /// @param selected True when the row currently has selection.
    /// @param incompatible True when the server's protocol cannot be joined.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @return True when the row was pressed this frame.
    /// @throws std::bad_alloc when eliding a text allocates.
    static bool row_pressed(engine::ui::frame &frame, engine::ui::widget_id id,
                            const engine::ui::rect &box,
                            const server_row_labels &labels, bool selected,
                            bool incompatible, float opacity);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SERVER_LIST_PAGE_H
