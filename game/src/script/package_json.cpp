#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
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
#include "manotete/game/script/package_parts.h"

namespace manotete::game::script {
namespace {
namespace fields = data::json_fields;

/// Reads the scene's own name and map index, clamping an index below `-1` to
/// `-1` so a corrupt value never indexes a map.
void read_scene_header(const json &scene_item, std::string &scene_name,
                       std::optional<int> &map_scene) {
    fields::read_string(scene_item, "name", scene_name);

    if (const auto index = scene_item.find("map_scene");
        index != scene_item.end() && index->is_number()) {
        // -1 is the package contract value for "no map scene".
        const int stored =
            std::max(index->get<int>(), data::no_map_scene_value);

        if (stored >= 0) {
            map_scene = stored;
        }
    }
}

/// Reads the scalar fields of one line; a tone outside the enum is ignored
/// instead of narrowing an arbitrary number.
void read_line_fields(const json &line_item, data::script_line &line) {
    fields::read_string(line_item, "music_id", line.music_id);
    fields::read_string(line_item, "speaker", line.speaker);
    fields::read_string(line_item, "spoken_text", line.spoken_text);
    fields::read_string(line_item, "voice", line.voice);
    fields::read_boolean(line_item, "voice_ready", line.voice_ready);

    if (const auto tone = line_item.find("tone");
        tone != line_item.end() && tone->is_number_integer()) {
        const int value = tone->get<int>();

        if (value >= 0 && value < static_cast<int>(data::tts_tone::Count)) {
            line.tone = static_cast<data::tts_tone>(value);
        }
    }
}

/// Reads the actor list of one line, stopping at the character limit so a
/// package cannot grow a cast the stage cannot draw.
void read_line_actors(const json &line_item, data::script_line &line) {
    const auto actors = line_item.find("actors");

    if (actors == line_item.end() || !actors->is_array()) {
        return;
    }

    for (const json &actor_item : *actors) {
        if (line.actors.size() >= data::script_actor_limit) {
            break;
        }

        if (!actor_item.is_object()) {
            continue;
        }

        const auto character_id = actor_item.find("character_id");
        const auto expression = actor_item.find("expression");

        if (character_id == actor_item.end() || !character_id->is_string() ||
            expression == actor_item.end() || !expression->is_string()) {
            continue;
        }

        data::script_actor actor;
        actor.character_id = character_id->get<std::string>();
        actor.expression = expression->get<std::string>();

        if (const auto position = actor_item.find("position");
            position != actor_item.end() && position->is_number()) {
            actor.position = std::clamp(position->get<int>(), 0, 2);
        }

        line.actors.push_back(std::move(actor));
    }
}

/// Adds one stored line to the document and fills the fields the package
/// carries; the text decides the line, everything else refines it.
void read_line(const json &line_item, data::script_document &result,
               int scene_index, data::script_scene_entry &entry) {
    std::string text_value;
    fields::read_string(line_item, "text", text_value);

    const std::optional<int> line_index = result.line_add(
        static_cast<std::size_t>(scene_index), std::move(text_value));

    if (!line_index) {
        return;
    }

    data::script_line &line =
        entry.lines.at(static_cast<std::size_t>(*line_index));

    read_line_fields(line_item, line);
    read_line_actors(line_item, line);
}

/// Reads every stored scene, keeping the document's own defaults for the
/// fields a package leaves out.
void read_scenes(const json &scenes, data::script_document &result) {
    for (const json &scene_item : scenes) {
        if (!scene_item.is_object()) {
            continue;
        }

        std::string scene_name(engine::i18n::tr(engine::i18n::key::labelScene));

        std::optional<int> map_scene;

        read_scene_header(scene_item, scene_name, map_scene);

        const int scene_index =
            result.scene_add(std::move(scene_name), map_scene);

        data::script_scene_entry &entry =
            result.scenes.at(static_cast<std::size_t>(scene_index));

        const auto lines = scene_item.find("lines");

        if (lines == scene_item.end() || !lines->is_array()) {
            continue;
        }

        for (const json &line_item : *lines) {
            if (!line_item.is_object()) {
                continue;
            }

            read_line(line_item, result, scene_index, entry);
        }
    }
}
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

        json lines = json::array();

        for (const data::script_line &line : entry.lines) {
            json line_item;
            line_item.update({{"text", line.text}});
            line_item.update({{"speaker", line.speaker}});
            line_item.update({{"spoken_text", line.spoken_text}});
            line_item.update({{"voice", line.voice}});
            line_item.update({{"voice_ready", line.voice_ready}});
            line_item.update({{"tone", static_cast<int>(line.tone)}});
            line_item.update({{"music_id", line.music_id}});

            json actors = json::array();

            for (const data::script_actor &actor : line.actors) {
                json actor_item;
                actor_item.update({{"character_id", actor.character_id}});
                actor_item.update({{"expression", actor.expression}});
                actor_item.update({{"position", actor.position}});
                actors.push_back(std::move(actor_item));
            }

            line_item.update({{"actors", std::move(actors)}});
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

bool script_from_json(const json &root, data::script_document &out) {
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
        read_scenes(*scenes, result);
    }

    out = std::move(result);
    return true;
}
} // namespace manotete::game::script
