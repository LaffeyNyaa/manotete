#ifndef MANOTETE_GAME_UI_NEW_GAME_FOOTER_H
#define MANOTETE_GAME_UI_NEW_GAME_FOOTER_H

#include <memory>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
class new_game_footer {
  public:
    new_game_footer();
    ~new_game_footer();
    new_game_footer(const new_game_footer &) = delete;
    new_game_footer &operator=(const new_game_footer &) = delete;
    new_game_footer(new_game_footer &&) = delete;
    new_game_footer &operator=(new_game_footer &&) = delete;

    /// Drops both role windows at once so their fades never outlive the page.
    /// @param game Game whose lobby role state is cleared.
    /// @param state New-game state whose role modals are released.
    static void drop_role_modals(core::game &game, new_game_state &state);

    /// Draws the status hint and Start button; a click starts hosting.
    /// @param frame Frame that owns the button and text surfaces.
    /// @param game Game whose lobby message and host start are used.
    /// @param footer Box the hint and Start button share.
    /// @param map_selected Whether a map is currently chosen.
    /// @param map_has_scenes Whether the chosen map has any scene.
    /// @param ready Whether hosting can start.
    /// @throws std::bad_alloc when a container grows.
    static void draw(engine::ui::frame &frame, core::game &game,
                     const engine::ui::rect &footer, bool map_selected,
                     bool map_has_scenes, bool ready);

  private:
    static void draw_start_hint(engine::ui::frame &frame,
                                const core::lobby_state &lobby,
                                bool map_selected, bool map_has_scenes,
                                const engine::ui::rect &message_box);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_FOOTER_H
