#include "manotete/game/ui/script_asset_paths.h"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <string>
#include <vector>

#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_editor_host.h"

namespace manotete::game::ui {
void script_asset_paths::append(core::game &game,
                                std::vector<std::string> &paths,
                                const std::string &relative) {
    if (!relative.empty()) {
        paths.push_back(game.absolute_path(relative));
    }
}

void script_asset_paths::append_sprites(core::game &game,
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

            script_asset_paths::append(
                game, paths,
                found != std::ranges::end(character->expressions)
                    ? found->sprite
                    : character->expressions.front().sprite);
        }
    }
}

void script_asset_paths::append_scene(core::game &game,
                                      const data::script_document &script,
                                      const data::map *map, std::size_t index,
                                      std::vector<std::string> &paths) {
    if (index >= script.scenes.size()) {
        return;
    }

    const data::script_scene_entry &scene = script.scenes.at(index);

    if (map != nullptr && scene.map_scene.has_value() &&
        static_cast<std::size_t>(*scene.map_scene) < map->scenes.size()) {
        script_asset_paths::append(
            game, paths,
            map->scenes.at(static_cast<std::size_t>(*scene.map_scene)).image);
    }

    script_asset_paths::append_sprites(game, scene, paths);
}

void script_asset_paths::dedupe(std::vector<std::string> &paths) {
    std::ranges::sort(paths);
    paths.erase(std::ranges::unique(paths).begin(), paths.end());
}
} // namespace manotete::game::ui
