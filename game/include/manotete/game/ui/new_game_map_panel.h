#ifndef MANOTETE_GAME_UI_NEW_GAME_MAP_PANEL_H
#define MANOTETE_GAME_UI_NEW_GAME_MAP_PANEL_H

#include <memory>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"

namespace manotete::game::ui {
class new_game_map_panel {
  public:
    new_game_map_panel();
    ~new_game_map_panel();
    new_game_map_panel(const new_game_map_panel &) = delete;
    new_game_map_panel &operator=(const new_game_map_panel &) = delete;
    new_game_map_panel(new_game_map_panel &&) = delete;
    new_game_map_panel &operator=(new_game_map_panel &&) = delete;

    /// Draws the tiled map cards and updates the selected map on click.
    /// @param frame Frame that owns the grid and scroll area.
    /// @param game Game whose map library and selection are used.
    /// @param panel Box the map picker occupies.
    /// @param assets_ready Whether thumbnails are ready to paint.
    /// @param opacity Thumbnail reveal opacity.
    /// @throws std::bad_alloc when a container grows.
    static void draw(engine::ui::frame &frame, core::game &game,
                     const engine::ui::rect &panel, bool assets_ready,
                     float opacity);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_MAP_PANEL_H
