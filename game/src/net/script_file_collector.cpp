#include "manotete/game/net/script_file_collector.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/net/resource_manifest.h"

namespace manotete::game::net::detail {
namespace {
const data::character *store_character(const data::store &store,
                                       std::string_view id) {
    for (const data::character &character_data : store.characters()) {
        if (character_data.id == id) {
            return &character_data;
        }
    }

    return nullptr;
}

const data::map *store_map(const data::store &store, std::string_view map_id) {
    if (map_id.empty()) {
        return nullptr;
    }

    for (const data::map &map_data : store.maps()) {
        if (map_data.id == map_id) {
            return &map_data;
        }
    }

    return nullptr;
}
} // namespace

void script_file_collector::append_file(std::vector<script_publish_file> &files,
                                        std::unordered_set<std::string> &seen,
                                        resource_kind kind,
                                        std::string_view rel) {
    if (rel.empty() || !seen.insert(std::string(rel)).second) {
        return;
    }

    script_publish_file file;
    file.kind = kind;
    file.rel.assign(rel);
    files.push_back(std::move(file));
}

void script_file_collector::append_actor_sprite(
    const data::store &store, std::vector<script_publish_file> &files,
    std::unordered_set<std::string> &seen, const data::script_actor &actor) {
    const data::character *owner = store_character(store, actor.character_id);

    if (owner == nullptr) {
        return;
    }

    for (const data::expression &expression_data : owner->expressions) {
        if (expression_data.name == actor.expression ||
            expression_data.sprite == actor.expression) {
            append_file(files, seen, resource_kind::CharacterSprite,
                        expression_data.sprite);

            break;
        }
    }
}

void script_file_collector::append_script_line_files(
    const data::store &store, std::vector<script_publish_file> &files,
    std::unordered_set<std::string> &seen, const data::script_line &line) {
    if (line.voice_ready) {
        append_file(files, seen, resource_kind::ScriptVoice, line.voice);
    }

    for (const data::script_actor &actor : line.actors) {
        append_actor_sprite(store, files, seen, actor);
    }
}

std::vector<script_publish_file>
script_file_collector::collect(const data::store &store,
                               const data::script_document &script) {
    std::vector<script_publish_file> files;
    std::unordered_set<std::string> seen;

    append_file(files, seen, resource_kind::ScriptJson,
                script_json_rel(script.id));

    const data::map *bound_map = store_map(store, script.map_id);

    if (bound_map != nullptr) {
        for (const data::scene &scene_data : bound_map->scenes) {
            append_file(files, seen, resource_kind::MapScene, scene_data.image);
        }

        for (const data::music_track &music : bound_map->musics) {
            append_file(files, seen, resource_kind::MapMusic, music.rel);
        }
    }

    for (const data::script_scene_entry &entry : script.scenes) {
        for (const data::script_line &line : entry.lines) {
            append_script_line_files(store, files, seen, line);
        }
    }

    for (script_publish_file &file : files) {
        file.path = store.path(file.rel);
    }

    // A document that arrived from a package can name a file outside the
    // library; such an entry has no path to hash, and publishing it would
    // serve whatever the path pointed at instead of the script's own files.
    std::erase_if(files, [](const script_publish_file &file) {
        return file.path.empty();
    });

    return files;
}
} // namespace manotete::game::net::detail
