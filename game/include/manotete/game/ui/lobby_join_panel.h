#ifndef MANOTETE_GAME_UI_LOBBY_JOIN_PANEL_H
#define MANOTETE_GAME_UI_LOBBY_JOIN_PANEL_H

#include <cstdint>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/screen_types.h"

namespace manotete::engine::ui {
class frame;
} // namespace manotete::engine::ui

namespace manotete::game::core {
class game;
} // namespace manotete::game::core

namespace manotete::game::net {
class session;
} // namespace manotete::game::net

namespace manotete::game::ui {
struct join_state;

/// The pending-session panel of the join screen: the connecting, room preview
/// and failure views, the fades between them and the server dialogs above.
struct lobby_join_panel {
    /// The join screen shows the server list or a panel over a pending session.
    enum class join_variant : std::uint8_t {
        Form = 0,
        Connecting,
        Preview,
        Failed,
    };

    /// Two side-by-side button boxes, bundled because two adjacent rects can
    /// silently trade places at a call site.
    struct button_pair {
        engine::ui::rect first;
        engine::ui::rect second;
    };

    /// Falls a stale join view back to the list. The view outlives the session,
    /// because the screen keeps drawing its panel through the fade out and the
    /// session is released only once the cover reaches the next screen; a
    /// preview or failed panel left behind would otherwise read a session that
    /// is gone.
    /// @param view View state read and updated for this frame.
    static void reset_join_view(join_state &view);

    /// Draws the waiting status of a connecting session.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param content Box the panel content occupies in logical pixels.
    /// @param opacity Clamped fade opacity in 0 to 1.
    static void draw_connecting(engine::ui::frame &frame,
                                const engine::ui::rect &content, float opacity);

    /// Draws why the session closed and the button that returns to the list.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param view View state read and updated for this frame.
    /// @param current Currently selected value or position.
    /// @param content Box the panel content occupies in logical pixels.
    /// @param opacity Clamped fade opacity in 0 to 1.
    static void draw_failed(core::game &game, join_state &view,
                            const net::session &current,
                            const engine::ui::rect &content, float opacity);

    /// Keeps the join panel faded with the desired variant, switching views
    /// only between frames where it is fully transparent.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @param wanted Count or index used by wanted.
    /// @throws std::exception when a called operation fails or allocates.
    static void advance_join_view(core::game &game, engine::ui::frame &frame,
                                  join_state &view, int wanted);

    /// The pending-session panel: connecting, the room preview or the failure.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param view View state read and updated for this frame.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param shown Borrowed join_variant supplied by the caller.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_joined_panel(core::game &game, join_state &view,
                                  engine::ui::frame &frame, join_variant shown,
                                  float opacity);

    /// Draws the add and delete server dialogs the join view carries.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param view View state read and updated for this frame.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_server_dialogs(core::game &game, engine::ui::frame &frame,
                                    join_state &view);

  private:
    /// The thumbnail the room offers, empty until its texture is uploaded.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param current Currently selected value or position.
    /// @throws std::bad_alloc when allocating, formatting or logging.
    static image preview_thumbnail(core::game &game,
                                   const net::session &current);

    /// Draws the room thumbnail or the placeholder while it uploads.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param current Currently selected value or position.
    /// @param box Box the picture fills in logical pixels.
    /// @param opacity Clamped fade opacity in 0 to 1.
    static void draw_thumbnail(core::game &game, const net::session &current,
                               const engine::ui::rect &box, float opacity);

    /// Draws the room preview with its two buttons.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param view View state read and updated for this frame.
    /// @param current Currently selected value or position.
    /// @param content Box the panel content occupies in logical pixels.
    /// @param opacity Clamped fade opacity in 0 to 1.
    static void draw_preview(core::game &game, join_state &view,
                             const net::session &current,
                             const engine::ui::rect &content, float opacity);
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LOBBY_JOIN_PANEL_H
