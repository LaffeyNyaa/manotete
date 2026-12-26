#ifndef MANOTETE_GAME_UI_LOBBY_LOADING_PANEL_H
#define MANOTETE_GAME_UI_LOBBY_LOADING_PANEL_H

namespace manotete::engine::ui {
class frame;
} // namespace manotete::engine::ui

namespace manotete::game::net {
class session;
} // namespace manotete::game::net

namespace manotete::game::ui::detail {
/// The centered panel of the lobby loading screen: the title, progress track
/// and the status lines of the session it shows.
class lobby_loading_panel {
  public:
    /// Draws the loading title, progress track and the detail, sync and error
    /// lines of the session.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param current Currently selected value or position.
    static void draw_progress(engine::ui::frame &frame,
                              const net::session &current);

    /// The reason a room closed, drawn behind the dialog the controller shows
    /// while the loading screen fades out.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param current Currently selected value or position.
    static void draw_closed(engine::ui::frame &frame,
                            const net::session &current);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_LOBBY_LOADING_PANEL_H
