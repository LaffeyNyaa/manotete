#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_PANEL_SYNC_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_PANEL_SYNC_H

namespace manotete::game::data {
struct script_line;
}

namespace manotete::game::ui {
struct script_state;

namespace detail {
/// Keeps the dialogue text area's buffer on the line the panels show, so a
/// selection change never leaves the previous line's text behind.
class script_edit_panel_sync {
  public:
    /// Reloads the editable text when the selection moved since the last frame.
    /// @param state Mutable state updated during the call.
    /// @param line Selected line, or nullptr when the scene holds none.
    static void sync_line_text(script_state &state, data::script_line *line);
};
} // namespace detail
} // namespace manotete::game::ui
#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_PANEL_SYNC_H
