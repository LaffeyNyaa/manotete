#include "manotete/game/data/entity_paths.h"

#include <algorithm>

#include "manotete/game/data/naming.h"

namespace manotete::game::data {

namespace {

std::string folder_prefix(std::string_view category, std::string_view id) {
    std::string prefix(category);
    prefix += '/';
    prefix += id;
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

void rewrite_character_paths(character &target, std::string_view old_id,
                             std::string_view new_id) {
    const std::string from = folder_prefix("characters", old_id);
    const std::string to = folder_prefix("characters", new_id);

    target.voice = rewrite_path_prefix(target.voice, from, to);

    std::ranges::for_each(target.expressions, [&from, &to](expression &item) {
        item.sprite = rewrite_path_prefix(item.sprite, from, to);
    });

    std::ranges::for_each(target.presets, [&from, &to](preset &item) {
        item.voice = rewrite_path_prefix(item.voice, from, to);
    });
}

void rewrite_map_paths(map &target, std::string_view old_id,
                       std::string_view new_id) {
    const std::string from = folder_prefix("maps", old_id);
    const std::string to = folder_prefix("maps", new_id);

    target.thumbnail = rewrite_path_prefix(target.thumbnail, from, to);

    std::ranges::for_each(target.scenes, [&from, &to](scene &item) {
        item.image = rewrite_path_prefix(item.image, from, to);
    });

    std::ranges::for_each(target.musics, [&from, &to](music_track &item) {
        item.rel = rewrite_path_prefix(item.rel, from, to);
    });
}

void rewrite_script_voice_paths(script_document &target,
                                std::string_view old_id,
                                std::string_view new_id) {
    const std::string from = folder_prefix("scripts", old_id);
    const std::string to = folder_prefix("scripts", new_id);

    std::ranges::for_each(
        target.scenes, [&from, &to](script_scene_entry &scene_entry) {
            std::ranges::for_each(
                scene_entry.lines, [&from, &to](script_line &line) {
                    line.voice = rewrite_path_prefix(line.voice, from, to);
                });
        });
}

bool rewrite_script_references(script_document &target,
                               const std::vector<id_pair> &characters,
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
