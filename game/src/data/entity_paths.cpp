#include "manotete/game/data/entity_paths.h"

#include <algorithm>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/game/data/naming.h"

namespace manotete::game::data {
namespace {
/// Where an entity lives: its category folder and the id under it; bundled so
/// a swapped pair cannot compile.
struct category_folder {
    std::string_view category;
    std::string_view id;
};

std::string folder_prefix(const category_folder &folder) {
    std::string prefix(folder.category);
    prefix += '/';
    prefix += folder.id;
    prefix += '/';
    return prefix;
}

std::string mapped_id(std::string_view current,
                      const std::vector<id_pair> &pairs) {
    const auto found =
        std::ranges::find_if(pairs, [current](const id_pair &pair) {
            return pair.first == current;
        });

    return found != pairs.end() ? found->second : std::string(current);
}
} // namespace

void entity_paths::rewrite_character_paths(character &target,
                                           const id_pair &rename) {
    const std::string from =
        folder_prefix({.category = "characters", .id = rename.first});

    const std::string to =
        folder_prefix({.category = "characters", .id = rename.second});

    const path_prefix_pair prefixes{.from = from, .to = to};

    entity_paths::rewrite_character_paths(target, prefixes);
}

void entity_paths::rewrite_character_paths(character &target,
                                           const path_prefix_pair &prefixes) {
    target.voice = rewrite_path_prefix(target.voice, prefixes);

    std::ranges::for_each(target.expressions, [&prefixes](expression &item) {
        item.sprite = rewrite_path_prefix(item.sprite, prefixes);
    });

    std::ranges::for_each(target.presets, [&prefixes](preset &item) {
        item.voice = rewrite_path_prefix(item.voice, prefixes);
    });
}

void entity_paths::rewrite_map_paths(map &target, const id_pair &rename) {
    const std::string from =
        folder_prefix({.category = "maps", .id = rename.first});

    const std::string to =
        folder_prefix({.category = "maps", .id = rename.second});

    const path_prefix_pair prefixes{.from = from, .to = to};

    entity_paths::rewrite_map_paths(target, prefixes);
}

void entity_paths::rewrite_map_paths(map &target,
                                     const path_prefix_pair &prefixes) {
    target.thumbnail = rewrite_path_prefix(target.thumbnail, prefixes);

    std::ranges::for_each(target.scenes, [&prefixes](scene &item) {
        item.image = rewrite_path_prefix(item.image, prefixes);
    });

    std::ranges::for_each(target.musics, [&prefixes](music_track &item) {
        item.rel = rewrite_path_prefix(item.rel, prefixes);
    });
}

void entity_paths::rewrite_script_voice_paths(script_document &target,
                                              const id_pair &rename) {
    const std::string from =
        folder_prefix({.category = "scripts", .id = rename.first});

    const std::string to =
        folder_prefix({.category = "scripts", .id = rename.second});

    const path_prefix_pair prefixes{.from = from, .to = to};

    std::ranges::for_each(
        target.scenes, [&prefixes](script_scene_entry &scene_entry) {
            std::ranges::for_each(
                scene_entry.lines, [&prefixes](script_line &line) {
                    line.voice = rewrite_path_prefix(line.voice, prefixes);
                });
        });

    // The snapshot documents copy the script's own folder prefix, so a renamed
    // or self-healed script id must repath them too or the next load loses the
    // sprites and music the snapshot captured.
    std::ranges::for_each(
        target.snapshot.characters, [&prefixes](character &item) {
            entity_paths::rewrite_character_paths(item, prefixes);
        });

    if (target.snapshot.bound_map.has_value()) {
        entity_paths::rewrite_map_paths(*target.snapshot.bound_map, prefixes);
    }
}

bool entity_paths::rewrite_script_references(
    script_document &target, const std::vector<id_pair> &characters,
    const std::vector<id_pair> &maps) {
    bool changed = false;

    const std::string bound = mapped_id(target.map_id, maps);

    if (bound != target.map_id) {
        target.map_id = bound;
        changed = true;
    }

    for (script_scene_entry &scene_entry : target.scenes) {
        for (script_line &line : scene_entry.lines) {
            if (!line.speaker.empty()) {
                const std::string speaker = mapped_id(line.speaker, characters);

                if (speaker != line.speaker) {
                    line.speaker = speaker;
                    changed = true;
                }
            }

            for (script_actor &actor : line.actors) {
                const std::string character_id =
                    mapped_id(actor.character_id, characters);

                if (character_id != actor.character_id) {
                    actor.character_id = character_id;
                    changed = true;
                }
            }
        }
    }

    return changed;
}
} // namespace manotete::game::data
