#include "manotete/game/ui/script_assets.h"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <vector>

#include "manotete/game/assets/cache.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/screen_assets.h"
#include "manotete/game/ui/script_edit_document.h"

namespace manotete::game::ui::script_assets {
namespace {
void append(core::state &game, std::vector<std::string> &paths,
            const std::string &relative) {
    if (!relative.empty()) {
        paths.push_back(core::absolute_path(game, relative));
    }
}

/// Adds a sprite per actor, falling back to the character's first expression
/// exactly like the stage, so the preview never stalls on a missing one.
void append_sprites(core::state &game, const data::script_scene_entry &scene,
                    std::vector<std::string> &paths) {
    for (const data::script_line &line : scene.lines) {
        for (const data::script_actor &actor : line.actors) {
            const data::character *character =
                script_edit::character_by_id(game, actor.character_id);

            if (character == nullptr || character->expressions.empty()) {
                continue;
            }

            const auto found = std::ranges::find_if(
                character->expressions, [&actor](const data::expression &item) {
                    return item.name == actor.expression;
                });

            append(game, paths,
                   found != std::ranges::end(character->expressions)
                       ? found->sprite
                       : character->expressions.front().sprite);
        }
    }
}

void append_scene(core::state &game, const data::script_document &script,
                  const data::map *map, std::size_t index,
                  std::vector<std::string> &paths) {
    if (index >= script.scenes.size()) {
        return;
    }

    const data::script_scene_entry &scene = script.scenes.at(index);

    if (map != nullptr && scene.map_scene.has_value() &&
        static_cast<std::size_t>(*scene.map_scene) < map->scenes.size()) {
        append(
            game, paths,
            map->scenes.at(static_cast<std::size_t>(*scene.map_scene)).image);
    }

    append_sprites(game, scene, paths);
}

/// One actor repeats across the lines of a scene, so drop the repeats before a
/// per-frame `ready` walks the list.
void dedupe(std::vector<std::string> &paths) {
    std::ranges::sort(paths);
    paths.erase(std::ranges::unique(paths).begin(), paths.end());
}
} // namespace

std::vector<std::string> scene_paths(core::state &game, std::size_t scene) {
    std::vector<std::string> paths;
    const data::script_document *script = script_edit::current_script(game);

    if (script == nullptr) {
        return paths;
    }

    append_scene(game, *script, script_edit::bound_map(game), scene, paths);
    dedupe(paths);

    return paths;
}

std::vector<std::string> script_paths(core::state &game) {
    std::vector<std::string> paths;
    const data::script_document *script = script_edit::current_script(game);

    if (script == nullptr) {
        return paths;
    }

    const data::map *map = script_edit::bound_map(game);

    for (std::size_t index = 0; index < script->scenes.size(); ++index) {
        append_scene(game, *script, map, index, paths);
    }

    dedupe(paths);

    return paths;
}

void prefetch(core::state &game, const std::vector<std::string> &paths) {
    for (const std::string &path : paths) {
        game.assets->prefetch(path);
    }
}

bool ready(core::state &game, const std::vector<std::string> &paths) {
    return screen_paths_ready(game, paths);
}
} // namespace manotete::game::ui::script_assets
