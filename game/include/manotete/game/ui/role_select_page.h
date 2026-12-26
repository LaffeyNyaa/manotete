#ifndef MANOTETE_GAME_UI_ROLE_SELECT_PAGE_H
#define MANOTETE_GAME_UI_ROLE_SELECT_PAGE_H

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/role_select_internal_types.h"

namespace manotete::game::net {
struct playable_role;
class session;
} // namespace manotete::game::net

namespace manotete::game::core {
class game;
}

namespace manotete::engine::ui {
class frame;
} // namespace manotete::engine::ui

namespace manotete::game::ui::detail {
/// The role picker's room summary, role cards and observer button.
class role_select_page {
  public:
    /// Claims the picked role and enters the room through the loading screen.
    /// @param game Game whose session is updated.
    /// @param role Role whose colour and permissions are resolved.
    /// @throws std::bad_alloc when the screen change allocates.
    static void claim(core::game &game, const net::playable_role &role);

    /// Draws the room name, map and player count line above the grid.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param current Session whose room metadata is read.
    /// @param at Top-left corner the summary starts from.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_summary(engine::ui::frame &frame,
                             const net::session &current,
                             const engine::ui::point &at);

    /// Draws the role grid followed by the observer button.
    /// @param game Game services supplying state, settings and engine handles.
    /// @param frame Current UI frame whose surface draws the widgets.
    /// @param boxes Measured page and viewport boxes.
    /// @param leaving True while the screen is fading out.
    /// @throws std::bad_alloc when drawing, formatting or allocating state.
    static void draw_role_select_cards(core::game &game,
                                       engine::ui::frame &frame,
                                       const role_select_boxes &boxes,
                                       bool leaving);

  private:
    static void draw_role_grid(core::game &game, engine::ui::frame &frame,
                               const role_select_boxes &boxes);

    static void draw_observer_button(core::game &game, engine::ui::frame &frame,
                                     const role_select_boxes &boxes,
                                     bool leaving);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_ROLE_SELECT_PAGE_H
