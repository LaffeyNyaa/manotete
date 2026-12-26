#ifndef MANOTETE_GAME_UI_RECORDING_LIST_COLUMN_H
#define MANOTETE_GAME_UI_RECORDING_LIST_COLUMN_H

#include <array>
#include <string_view>

#include "manotete/engine/ui/types.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/ui/action_group.h"

namespace manotete::engine::ui {
class frame;
} // namespace manotete::engine::ui

namespace manotete::game::core {
class game;
} // namespace manotete::game::core

namespace manotete::game::ui {
struct recording_manager_state;
} // namespace manotete::game::ui

namespace manotete::game::ui::detail {
/// The recording manager's library column: one entry's paint and the action
/// band under the list, whose four buttons share one width and fold together.
class recording_list_column {
  public:
    /// The four library action labels in draw order.
    /// @return Localized labels of the rename, delete, import and export
    /// actions.
    static std::array<std::string_view, 4> action_labels();

    /// Paints one recording row and reports whether it was pressed.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param entry Recording the row shows.
    /// @param selected True when the row currently has selection.
    /// @return True when the row was pressed this frame.
    /// @throws std::bad_alloc when drawing allocates cached text.
    static bool draw_list_row(engine::ui::frame &frame,
                              const engine::ui::widget_id &id,
                              const engine::ui::rect &box,
                              const recording::recording_info &entry,
                              bool selected);

    /// Draws the library actions with one shared width per fold row; `origin`
    /// anchors the band and `opacity` gates the group so a future column fade
    /// takes the buttons along.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state Mutable state updated during the call.
    /// @param group Read-only action_group borrowed for the call.
    /// @param origin Read-only point borrowed for the call.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when allocating state or buffers.
    static void draw_actions(core::game &game, engine::ui::frame &frame,
                             recording_manager_state &state,
                             const action_group &group,
                             const engine::ui::point &origin, float opacity);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_RECORDING_LIST_COLUMN_H
