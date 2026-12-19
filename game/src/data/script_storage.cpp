#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/storage.h"
#include "manotete/game/data/storage_json.h"

namespace manotete::game::data {
namespace {
using json = nlohmann::ordered_json;

script_document reset_script(std::string_view id) {
    script_document script_data;
    script_data.id = std::string(id);

    script_data.name =
        std::string(engine::i18n::tr(engine::i18n::key::scriptNew));

    return script_data;
}

void read_text_field(const json &root, std::string_view key,
                     std::string &target) {
    const auto it = root.find(key);

    if (it != root.end() && it->is_string()) {
        target = it->get<std::string>();
    }
}

void read_flag_field(const json &root, std::string_view key, bool &target) {
    const auto it = root.find(key);

    if (it != root.end() && it->is_boolean()) {
        target = it->get<bool>();
    }
}

/// A tone outside the enum keeps the default; the stored number is read as
/// wide as json can offer before the range test.
void read_tone_field(const json &root, tts_tone &tone) {
    const auto it = root.find("tone");

    if (it == root.end() || !it->is_number_integer()) {
        return;
    }

    const std::int64_t value = it->get<std::int64_t>();

    if (value >= 0 && value < static_cast<std::int64_t>(tts_tone::Count)) {
        tone = static_cast<tts_tone>(static_cast<int>(value));
    }
}

void parse_line_actors(const json &line_item, script_line &line) {
    const auto actors = line_item.find("actors");

    if (actors == line_item.end() || !actors->is_array()) {
        return;
    }

    for (const json &actor_item : *actors) {
        if (line.actors.size() >= script_actor_limit) {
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

        script_actor actor;
        actor.character_id = character_id->get<std::string>();
        actor.expression = expression->get<std::string>();

        if (const auto position = actor_item.find("position");
            position != actor_item.end() && position->is_number()) {
            actor.position = std::clamp(position->get<int>(), 0, 2);
        }

        line.actors.push_back(std::move(actor));
    }
}

void parse_script_line(const json &line_item, script_document &script_data,
                       script_scene_entry &entry, int scene_index) {
    if (!line_item.is_object()) {
        return;
    }

    std::string text_value;
    read_text_field(line_item, "text", text_value);

    const std::optional<int> line_index = script_data.line_add(
        static_cast<std::size_t>(scene_index), std::move(text_value));

    if (!line_index) {
        return;
    }

    script_line &line = entry.lines.at(static_cast<std::size_t>(*line_index));

    read_text_field(line_item, "music_id", line.music_id);
    read_text_field(line_item, "speaker", line.speaker);
    read_text_field(line_item, "spoken_text", line.spoken_text);
    read_text_field(line_item, "voice", line.voice);
    read_flag_field(line_item, "voice_ready", line.voice_ready);
    read_tone_field(line_item, line.tone);
    parse_line_actors(line_item, line);
}

void parse_script_scene(const json &scene_item, script_document &script_data) {
    if (!scene_item.is_object()) {
        return;
    }

    std::string scene_name(engine::i18n::tr(engine::i18n::key::labelScene));
    read_text_field(scene_item, "name", scene_name);

    // The stored contract keeps a negative number for "unbound"; anything
    // below zero lands as no scene at all.
    std::optional<int> map_scene;

    if (const auto index = scene_item.find("map_scene");
        index != scene_item.end() && index->is_number()) {
        const int stored = index->get<int>();

        if (stored >= 0) {
            map_scene = stored;
        }
    }

    const int scene_index =
        script_data.scene_add(std::move(scene_name), map_scene);

    script_scene_entry &entry =
        script_data.scenes.at(static_cast<std::size_t>(scene_index));

    const auto lines = scene_item.find("lines");

    if (lines == scene_item.end() || !lines->is_array()) {
        return;
    }

    for (const json &line_item : *lines) {
        parse_script_line(line_item, script_data, entry, scene_index);
    }
}

bool parse_script(store &data, const std::string &directory,
                  std::string_view dir_id) {
    const std::optional<json> document =
        storage_detail::read_document(directory, "script.json");

    if (!document) {
        return false;
    }

    const json &root = *document;

    script_document script_data = reset_script(dir_id);

    std::string stored_id;
    read_text_field(root, "id", stored_id);
    read_text_field(root, "name", script_data.name);
    read_text_field(root, "map_id", script_data.map_id);

    if (const auto scenes = root.find("scenes");
        scenes != root.end() && scenes->is_array()) {
        for (const json &scene_item : *scenes) {
            parse_script_scene(scene_item, script_data);
        }
    }

    if (!stored_id.empty() && stored_id != dir_id) {
        rewrite_script_voice_paths(script_data,
                                   {stored_id, std::string(dir_id)});

        std::ignore = data.script_save(script_data);
    }

    data.scripts().push_back(std::move(script_data));
    return true;
}
} // namespace

void load_scripts(store &data) {
    const std::string directory = engine::platform::file::join(
        {.directory = data.user_dir(), .name = "scripts"});

    for (const std::string &entry : engine::platform::file::entries(
             directory, "*",
             engine::platform::file::entry_filter::Directories)) {
        parse_script(data,
                     engine::platform::file::join(
                         {.directory = directory, .name = entry}),
                     entry);
    }
}
} // namespace manotete::game::data
