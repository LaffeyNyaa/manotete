#include "manotete/game/ui/script_assets.h"

#include <cstddef>
#include <string>
#include <vector>

#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/script_asset_paths.h"
#include "manotete/game/ui/script_editor_host.h"

namespace manotete::game::ui {
namespace {
using detail::script_asset_paths;
} // namespace

std::vector<std::string>
ui::script_editor_host::scene_paths(std::size_t scene) const {
    core::game &game = owner();
    std::vector<std::string> paths;
    const data::script_document *script = game.script_ui().current_script();

    if (script == nullptr) {
        return paths;
    }

    script_asset_paths::append_scene(
        game, *script, game.script_ui().bound_map(), scene, paths);

    script_asset_paths::dedupe(paths);

    return paths;
}

std::vector<std::string> ui::script_editor_host::script_paths() const {
    core::game &game = owner();
    std::vector<std::string> paths;
    const data::script_document *script = game.script_ui().current_script();

    if (script == nullptr) {
        return paths;
    }

    const data::map *map = game.script_ui().bound_map();

    for (std::size_t index = 0; index < script->scenes.size(); ++index) {
        script_asset_paths::append_scene(game, *script, map, index, paths);
    }

    script_asset_paths::dedupe(paths);

    return paths;
}

void ui::script_editor_host::prefetch(
    const std::vector<std::string> &paths) const {
    core::game &game = owner();

    for (const std::string &path : paths) {
        game.assets()->prefetch(path);
    }
}

bool ui::script_editor_host::ready(
    const std::vector<std::string> &paths) const {
    core::game &game = owner();
    return game.screens_ui().screen_paths_ready(paths);
}
} // namespace manotete::game::ui
