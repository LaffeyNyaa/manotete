#include <algorithm>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_json.h"
#include "manotete/game/script/package_json_reader.h"
#include "manotete/game/script/package_parts.h"

namespace manotete::game::script {
namespace {
using fields = data::json_field_reader;
} // namespace

json script_to_json(const data::script_document &script) {
    json root;
    root.update({{"id", script.id}});
    root.update({{"name", script.name}});
    root.update({{"map_id", script.map_id}});

    json scenes = json::array();

    for (const data::script_scene_entry &entry : script.scenes) {
        json scene_item;
        scene_item.update({{"name", entry.name}});

        // -1 is the package contract value for "no map scene".
        const int stored_map_scene =
            entry.map_scene.value_or(data::no_map_scene_value);

        scene_item.update({{"map_scene", stored_map_scene}});
        scene_item.update({{"indoor_echo", entry.indoor_echo}});

        json lines = json::array();

        for (const data::script_line &line : entry.lines) {
            json line_item = data::script_json::line_to_json(line);

            line_item.update(
                {{"actors", data::script_json::line_actors_to_json(line)}});

            lines.push_back(std::move(line_item));
        }

        scene_item.update({{"lines", std::move(lines)}});
        scenes.push_back(std::move(scene_item));
    }

    root.update({{"scenes", std::move(scenes)}});
    return root;
}

json map_to_json(const data::map *map_data) {
    json root = json::object();

    if (map_data == nullptr) {
        return root;
    }

    root.update({{"id", map_data->id}});
    root.update({{"name", map_data->name}});
    root.update({{"thumbnail", map_data->thumbnail}});
    root.update({{"background", map_data->background}});

    // -1 is the package contract value for "no spawn scene".
    const int stored_spawn_scene =
        map_data->spawn_scene.value_or(data::no_spawn_scene_value);

    root.update({{"spawn_scene", stored_spawn_scene}});

    json scenes = json::array();

    std::ranges::transform(map_data->scenes, std::back_inserter(scenes),
                           [](const data::scene &scene_data) {
                               return data::model_json::scene_to_json(
                                   scene_data);
                           });

    root.update({{"scenes", std::move(scenes)}});

    json musics = json::array();

    std::ranges::transform(map_data->musics, std::back_inserter(musics),
                           [](const data::music_track &music) {
                               return data::model_json::music_to_json(music);
                           });

    root.update({{"musics", std::move(musics)}});
    return root;
}

const data::map *find_map(const data::store &data, std::string_view id) {
    const auto found = std::ranges::find(data.maps(), id, &data::map::id);
    return found != data.maps().end() ? &*found : nullptr;
}

bool package_json_codec::script_from_json(const json &root,
                                          data::script_document &out) {
    if (!root.is_object()) {
        return false;
    }

    data::script_document result;
    result.name = std::string(engine::i18n::tr(engine::i18n::key::scriptNew));

    fields::read_string(root, "id", result.id);
    fields::read_string(root, "name", result.name);
    fields::read_string(root, "map_id", result.map_id);

    const auto scenes = root.find("scenes");

    if (scenes != root.end() && scenes->is_array()) {
        package_json_reader::read_scenes(*scenes, result);
    }

    out = std::move(result);
    return true;
}
} // namespace manotete::game::script
