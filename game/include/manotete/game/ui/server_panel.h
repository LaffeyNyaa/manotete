#ifndef MANOTETE_GAME_UI_SERVER_PANEL_H
#define MANOTETE_GAME_UI_SERVER_PANEL_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/room_driver.h"
#include "manotete/game/ui/play_layout.h"
#include "manotete/game/ui/play_view.h"

namespace manotete::game::ui::detail {
/// The square the server panel's map thumbnail fills; the player table below it
/// starts under this box, so the two blocks line up on every window size.
inline constexpr float server_thumb_size = 202.0F;

/// The gap between the thumbnail and the three summary lines.
inline constexpr float server_info_gap = 20.0F;

inline constexpr float server_line_height = 44.0F;

/// The column the three summary labels keep so their values start on one edge.
inline constexpr float server_label_width = 76.0F;

inline constexpr float admin_button_height = 64.0F;

/// The gap between two admin entries, which the optional entries keep too so
/// the column reads as one stack whatever the room offers.
inline constexpr float admin_button_gap = 12.0F;

inline constexpr int admin_button_size = 20;

/// The server panel of the play screen: the room summary above the player
/// table and the admin column under it, which the panel and the admin overlay
/// both draw from.
class server_panel {
  public:
    /// Draws the map thumbnail of the room, or the loading placeholder while
    /// the picture is not local on this machine.
    /// @param game Game services supplying the cached textures.
    /// @param frame Current UI frame whose surface draws the widget.
    /// @param box Square the thumbnail occupies.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when resolving the texture path allocates.
    static void draw_server_thumb(core::game &game, frame &frame,
                                  const rect &box, float opacity);

    /// Draws the room's name, its map name and its people count beside the
    /// thumbnail, so the panel names the server it shows.
    /// @param game Game services supplying the room state.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param body Inner body rectangle in logical pixels.
    /// @param opacity Clamped fade opacity in 0 to 1.
    /// @throws std::bad_alloc when formatting the people count allocates.
    static void draw_server_summary(core::game &game, frame &frame,
                                    const rect &body, float opacity);

    /// Draws the entries every admin column carries, login, kick, broadcast and
    /// items, and returns the top edge its optional entries start on.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state Play screen state whose modal flags the buttons set.
    /// @param room Room state deciding which entries are enabled.
    /// @param body Inner body rectangle in logical pixels.
    /// @param metrics Read-only admin_column_metrics borrowed for the call.
    /// @return The top edge below the last drawn entry.
    static float draw_common_admin_buttons(frame &frame, play_view &state,
                                           const play::room &room,
                                           const rect &body,
                                           const admin_column_metrics &metrics);

    /// Draws the script and bots entries when the room offers them, starting at
    /// the edge the common entries left.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param state Play screen state whose window flags the buttons set.
    /// @param room Room state deciding which entries are enabled.
    /// @param driver Room driver reporting the offered capabilities.
    /// @param body Inner body rectangle in logical pixels.
    /// @param metrics Read-only admin_column_metrics borrowed for the call.
    /// @param next_y Top edge the first optional entry starts on.
    static void draw_optional_admin_buttons(frame &frame, play_view &state,
                                            const play::room &room,
                                            play::room_driver *driver,
                                            const rect &body,
                                            const admin_column_metrics &metrics,
                                            float next_y);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SERVER_PANEL_H
