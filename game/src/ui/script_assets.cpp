#include "manotete/game/ui/script_assets.h"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <vector>

#include "manotete/game/assets/cache.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_editor_host.h"

namespace manotete::game::ui::script_assets {
namespace {
struct script_assets_local {

    static void append(core::game &game, std::vector<std::string> &paths,
                       const std::string &relative);

    static void

    append_sprites(core::game &game, const data::script_scene_entry &scene,
                   std::vector<std::string> &paths);

    static void append_scene(core::game &game,
                             const data::script_document &script,
                             const data::map *map, std::size_t index,
                             std::vector<std::string> &paths);

    static void dedupe(std::vector<std::string> &paths);
};
} // namespace
} // namespace manotete::game::ui::script_assets

namespace manotete::game::ui::script_assets {
namespace {
void script_assets_local::append(core::game &game,
                                 std::vector<std::string> &paths,
                                 const std::string &relative) {
    if (!relative.empty()) {
        paths.push_back(game.absolute_path(relative));
    }
}

/// Adds a sprite per actor, falling back to the character's first expression
/// exactly like the stage, so the preview never stalls on a missing one.
/// @param game Game services supplying state, settings and engine handles.
/// @param scene Scene identifier selecting the displayed scene.
/// @param paths Borrowed std::vector<std::string> supplied by the caller.
/// @throws std::bad_alloc when allocating state or buffers.
void script_assets_local::append_sprites(core::game &game,
                                         const data::script_scene_entry &scene,
                                         std::vector<std::string> &paths) {
    for (const data::script_line &line : scene.lines) {
        for (const data::script_actor &actor : line.actors) {
            const data::character *character =
                game.script_ui().character_by_id(actor.character_id);

            if (character == nullptr || character->expressions.empty()) {
                continue;
            }

            const auto found = std::ranges::find_if(
                character->expressions, [&actor](const data::expression &item) {
                    return item.name == actor.expression;
                });

            script_assets_local::append(
                game, paths,
                found != std::ranges::end(character->expressions)
                    ? found->sprite
                    : character->expressions.front().sprite);
        }
    }
}

void script_assets_local::append_scene(core::game &game,
                                       const data::script_document &script,
                                       const data::map *map, std::size_t index,
                                       std::vector<std::string> &paths) {
    if (index >= script.scenes.size()) {
        return;
    }

    const data::script_scene_entry &scene = script.scenes.at(index);

    if (map != nullptr && scene.map_scene.has_value() &&
        static_cast<std::size_t>(*scene.map_scene) < map->scenes.size()) {
        script_assets_local::append(
            game, paths,
            map->scenes.at(static_cast<std::size_t>(*scene.map_scene)).image);
    }

    script_assets_local::append_sprites(game, scene, paths);
}

/// One actor repeats across the lines of a scene, so drop the repeats before a
/// per-frame `ready` walks the list.
/// @param paths Borrowed std::vector<std::string> supplied by the caller.
/// @throws std::bad_alloc when allocating state or buffers.
void script_assets_local::dedupe(std::vector<std::string> &paths) {
    std::ranges::sort(paths);
    paths.erase(std::ranges::unique(paths).begin(), paths.end());
}
} // namespace
} // namespace manotete::game::ui::script_assets

namespace manotete::game::ui {
std::vector<std::string>
ui::script_editor_host::scene_paths(std::size_t scene) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_assets;
    std::vector<std::string> paths;
    const data::script_document *script = game.script_ui().current_script();

    if (script == nullptr) {
        return paths;
    }

    script_assets_local::append_scene(
        game, *script, game.script_ui().bound_map(), scene, paths);

    script_assets_local::dedupe(paths);

    return paths;
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_assets {

} // namespace manotete::game::ui::script_assets

namespace manotete::game::ui {
std::vector<std::string> ui::script_editor_host::script_paths() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_assets;
    std::vector<std::string> paths;
    const data::script_document *script = game.script_ui().current_script();

    if (script == nullptr) {
        return paths;
    }

    const data::map *map = game.script_ui().bound_map();

    for (std::size_t index = 0; index < script->scenes.size(); ++index) {
        script_assets_local::append_scene(game, *script, map, index, paths);
    }

    script_assets_local::dedupe(paths);

    return paths;
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_assets {

} // namespace manotete::game::ui::script_assets

namespace manotete::game::ui {
void ui::script_editor_host::prefetch(
    const std::vector<std::string> &paths) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_assets;

    for (const std::string &path : paths) {
        game.assets()->prefetch(path);
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_assets {

} // namespace manotete::game::ui::script_assets

namespace manotete::game::ui {
bool ui::script_editor_host::ready(
    const std::vector<std::string> &paths) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_assets;
    return game.screens_ui().screen_paths_ready(paths);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_assets {
} // namespace manotete::game::ui::script_assets
