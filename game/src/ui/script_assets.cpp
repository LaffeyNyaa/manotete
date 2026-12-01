#include "script_assets.h"

#include <algorithm>
#include <string>
#include <vector>

#include "mano/game/assets/cache.h"
#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/ui/screen_assets.h"

namespace mano::game::ui::script_assets {

namespace {

const data::script_document *current_script(core::state &game) {
    if (game.data == nullptr ||
        game.script_editor.script_index >= game.data->scripts().size()) {
        return nullptr;
    }

    return &game.data->scripts()[game.script_editor.script_index];
}

const data::map *bound_map(core::state &game,
                           const data::script_document &script) {
    for (const data::map &entry : game.data->maps()) {
        if (entry.id == script.map_id) {
            return &entry;
        }
    }

    return nullptr;
}

const data::character *find_character(core::state &game,
                                      const std::string &id) {
    for (const data::character &entry : game.data->characters()) {
        if (entry.id == id) {
            return &entry;
        }
    }

    return nullptr;
}

void append(core::state &game, std::vector<std::string> &paths,
            const std::string &relative) {
    if (!relative.empty()) {
        paths.push_back(core::absolute_path(game, relative));
    }
}

/** Adds a sprite per actor, falling back to the character's first expression
    exactly like the stage, so the preview never stalls on a missing one. */
void append_sprites(core::state &game, const data::script_scene_entry &scene,
                    std::vector<std::string> &paths) {
    for (const data::script_line &line : scene.lines) {
        for (const data::script_actor &actor : line.actors) {
            const data::character *character =
                find_character(game, actor.character_id);

            if (character == nullptr || character->expressions.empty()) {
                continue;
            }

            const data::expression *expression =
                &character->expressions.front();

            for (const data::expression &item : character->expressions) {
                if (item.name == actor.expression) {
                    expression = &item;
                    break;
                }
            }

            append(game, paths, expression->sprite);
        }
    }
}

void append_scene(core::state &game, const data::script_document &script,
                  const data::map *map, std::size_t index,
                  std::vector<std::string> &paths) {
    if (index >= script.scenes.size()) {
        return;
    }

    const data::script_scene_entry &scene = script.scenes[index];

    if (map != nullptr && scene.map_scene >= 0 &&
        static_cast<std::size_t>(scene.map_scene) < map->scenes.size()) {
        append(game, paths,
               map->scenes[static_cast<std::size_t>(scene.map_scene)].image);
    }

    append_sprites(game, scene, paths);
}

} // namespace

namespace {

/** One actor repeats across the lines of a scene, so drop the repeats before a
    per-frame `ready` walks the list. */
void dedupe(std::vector<std::string> &paths) {
    std::sort(paths.begin(), paths.end());
    paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
}

} // namespace

std::vector<std::string> scene_paths(core::state &game, std::size_t scene) {
    std::vector<std::string> paths;
    const data::script_document *script = current_script(game);

    if (script == nullptr) {
        return paths;
    }

    append_scene(game, *script, bound_map(game, *script), scene, paths);
    dedupe(paths);

    return paths;
}

std::vector<std::string> script_paths(core::state &game) {
    std::vector<std::string> paths;
    const data::script_document *script = current_script(game);

    if (script == nullptr) {
        return paths;
    }

    const data::map *map = bound_map(game, *script);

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

} // namespace mano::game::ui::script_assets
