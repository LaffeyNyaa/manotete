#ifndef MANOTETE_GAME_UI_SCRIPT_LIST_PAGE_H
#define MANOTETE_GAME_UI_SCRIPT_LIST_PAGE_H

#include <cstddef>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/state_script.h"

namespace manotete::game::core {
class game;
} // namespace manotete::game::core

namespace manotete::game::ui {
/// The script list's own work: keeping the selection inside the library,
/// duplicating and opening a script, its action band and one row's paint.
class script_list_page {
  public:
    static constexpr float script_list_panel_gap = 16.0F;
    static constexpr float script_list_actions_gap = 12.0F;
    static constexpr float script_list_actions_height = 34.0F;
    static constexpr float script_list_action_gap = 8.0F;
    static constexpr float script_list_row_height = 34.0F;
    static constexpr float script_list_row_gap = 6.0F;
    static constexpr float script_list_panel_padding = 16.0F;
    static constexpr float script_list_empty_line = 30.0F;
    static constexpr float script_list_row_text_padding = 13.0F;

    /// Clamps the editor's selection back into the library after a delete.
    /// @param game Game whose script library and selection are read.
    static void clamp_selection(core::game &game);

    /// Copies the selected script under the next free numbered name and selects
    /// the copy.
    /// @param game Game whose script library receives the copy.
    /// @throws std::exception when naming or saving the copy fails.
    static void duplicate_script(core::game &game);

    /// Opens the selected script in the editor.
    /// @param game Game whose editor is entered.
    static void open_script(core::game &game);

    /// Draws the seven actions in one equal-width band at the page's bottom.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state Script state updated when an action opens a dialog.
    /// @throws std::bad_alloc when a dialog names a package.
    static void draw_actions(core::game &game, engine::ui::frame &frame,
                             script_state &state);

    /// Paints one script row and reports whether it was pressed.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param id Widget identifier carrying pressed state across frames.
    /// @param box Rectangle the widget occupies in logical pixels.
    /// @param text Name the row shows.
    /// @param selected True when the row currently has selection.
    /// @return True when the row was pressed this frame.
    /// @throws std::bad_alloc when drawing allocates cached text.
    static bool draw_script_row(engine::ui::frame &frame,
                                const engine::ui::widget_id &id,
                                const engine::ui::rect &box,
                                std::string_view text, bool selected);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCRIPT_LIST_PAGE_H
