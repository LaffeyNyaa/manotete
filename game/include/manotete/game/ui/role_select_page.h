#ifndef MANOTETE_GAME_UI_ROLE_SELECT_PAGE_H
#define MANOTETE_GAME_UI_ROLE_SELECT_PAGE_H

#include "manotete/engine/ui/types.h"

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

namespace manotete::game::ui {
/// The role picker's room summary, role cards and observer button.
class role_select_page {
  public:
    /// The outer page box and the inner scroll viewport of the role picker.
    struct role_select_boxes {
        engine::ui::rect scroll;
        engine::ui::rect body;
    };

    static constexpr float role_summary_gap = 14.0F;
    static constexpr float role_summary_line = 26.0F;
    static constexpr float role_summary_spacing = 24.0F;
    static constexpr float role_scroll_gap = 16.0F;
    static constexpr float role_scroll_padding = 16.0F;
    static constexpr float role_scroll_radius = 12.0F;
    static constexpr float role_card_width = 160.0F;
    static constexpr float role_card_height = 240.0F;
    static constexpr float role_card_margin = 12.0F;
    static constexpr int role_empty_gap = 24;
    static constexpr float role_observer_button_height = 46.0F;
    static constexpr float role_observer_button_gap = 12.0F;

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
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ROLE_SELECT_PAGE_H
