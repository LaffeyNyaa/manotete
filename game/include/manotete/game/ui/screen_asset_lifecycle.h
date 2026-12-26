#ifndef MANOTETE_GAME_UI_SCREEN_ASSET_LIFECYCLE_H
#define MANOTETE_GAME_UI_SCREEN_ASSET_LIFECYCLE_H

#include <string>
#include <vector>

#include "manotete/game/ui/screens.h"

namespace manotete::game::core {
class game;
}

namespace manotete::game::ui::detail {
/// The textures a screen needs before it may fade in, and the view state to
/// clear when a screen is left so its assets load again on the next entry.
class screen_asset_lifecycle {
  public:
    /// The relative asset paths the screen at `target` draws.
    /// @param game Game whose library and open views are read.
    /// @param target Screen about to be shown.
    /// @throws std::bad_alloc when the path list grows.
    static std::vector<std::string> screen_textures(core::game &game,
                                                    core::screen target);

    /// Clears the readiness flags and preview state of the screen left behind.
    /// @param game Game whose views are reset.
    /// @param from Screen being left.
    /// @throws std::bad_alloc when a container is cleared or rebuilt.
    static void reset_screen_view(core::game &game, core::screen from);

  private:
    /// Appends `relative` unless it is empty, so a missing thumbnail never
    /// asks the cache for the empty path.
    static void append_texture(std::vector<std::string> &paths,
                               const std::string &relative);
};
} // namespace manotete::game::ui::detail

#endif // MANOTETE_GAME_UI_SCREEN_ASSET_LIFECYCLE_H
