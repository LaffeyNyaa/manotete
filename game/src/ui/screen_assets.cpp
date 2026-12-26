#include "manotete/game/ui/screen_assets.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/asset_path.h"
#include "manotete/game/ui/screen_asset_lifecycle.h"
#include "manotete/game/ui/screen_host.h"

namespace manotete::game::ui {
bool ui::screen_host::screen_assets_ready(core::screen target) const {
    core::game &game = owner();

    const std::vector<std::string> paths =
        detail::screen_asset_lifecycle::screen_textures(game, target);

    return game.screens_ui().screen_paths_ready(paths);
}

bool ui::screen_host::screen_assets_ready(core::screen target,
                                          std::vector<std::string> &paths,
                                          std::size_t &revision) const {
    core::game &game = owner();

    if (revision != game.packages().revision() || paths.empty()) {
        paths = detail::screen_asset_lifecycle::screen_textures(game, target);
        revision = game.packages().revision();
    }

    return game.screens_ui().screen_paths_ready(paths);
}

bool ui::screen_host::screen_paths_ready(
    const std::vector<std::string> &paths) const {
    core::game &game = owner();
    bool ready = true;

    for (const std::string &path : paths) {
        const std::string_view resolved =
            game.screens_ui().screen_asset_path(path);

        game.assets()->prefetch(resolved);

        if (!game.assets()->settled(resolved)) {
            ready = false;
        }
    }

    return ready;
}

void ui::screen_host::release_screen_assets(core::screen from) const {
    core::game &game = owner();

    // The in-game server panel still shows the room thumbnail, so it stays
    // cached while the session runs; leaving the session drops it.
    if (from != core::screen::JoinGame || game.session() == nullptr) {
        for (const std::string &relative :
             detail::screen_asset_lifecycle::screen_textures(game, from)) {
            game.assets()->drop(game.screens_ui().screen_asset_path(relative));
        }
    }

    detail::screen_asset_lifecycle::reset_screen_view(game, from);
}
} // namespace manotete::game::ui
