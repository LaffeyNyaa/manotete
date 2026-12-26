#include "manotete/game/data/script_json.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/tone.h"

namespace manotete::game::data::script_json {
script_line line_from_json(const json &line_item) {
    script_line line;
    json_field_reader::read_string(line_item, "text", line.text);
    json_field_reader::read_string(line_item, "music_id", line.music_id);
    json_field_reader::read_string(line_item, "speaker", line.speaker);
    json_field_reader::read_string(line_item, "spoken_text", line.spoken_text);
    json_field_reader::read_string(line_item, "voice", line.voice);
    json_field_reader::read_boolean(line_item, "voice_ready", line.voice_ready);

    // A tone outside the enum keeps the default; the stored number is read as
    // wide as json can offer before the range test.
    std::int64_t tone = 0;

    if (json_field_reader::read_integer(line_item, "tone", tone) && tone >= 0 &&
        tone < static_cast<std::int64_t>(tts_tone::Count)) {
        line.tone = static_cast<tts_tone>(static_cast<int>(tone));
    }

    return line;
}

std::vector<script_actor> actors_from_json(const json &line_item) {
    std::vector<script_actor> actors;
    const auto items = line_item.find("actors");

    if (items == line_item.end() || !items->is_array()) {
        return actors;
    }

    actors.reserve(std::min(items->size(), script_actor_limit));

    for (const json &actor_item : *items) {
        if (actors.size() >= script_actor_limit) {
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

        actors.push_back(std::move(actor));
    }

    return actors;
}

std::optional<int> map_scene_from_json(const json &scene_item) {
    const auto index = scene_item.find("map_scene");

    if (index == scene_item.end() || !index->is_number()) {
        return std::nullopt;
    }

    const int stored = index->get<int>();

    if (stored >= 0) {
        return stored;
    }

    return std::nullopt;
}

std::optional<bool> indoor_echo_from_json(const json &scene_item) {
    const auto echo = scene_item.find("indoor_echo");

    if (echo == scene_item.end() || !echo->is_boolean()) {
        return std::nullopt;
    }

    return echo->get<bool>();
}

json line_to_json(const script_line &line) {
    json line_item;
    line_item.update({{"text", line.text}});
    line_item.update({{"speaker", line.speaker}});
    line_item.update({{"spoken_text", line.spoken_text}});
    line_item.update({{"voice", line.voice}});
    line_item.update({{"voice_ready", line.voice_ready}});
    line_item.update({{"tone", static_cast<int>(line.tone)}});
    line_item.update({{"music_id", line.music_id}});
    return line_item;
}

json line_actors_to_json(const script_line &line) {
    json actors = json::array();

    for (const script_actor &actor : line.actors) {
        json actor_item;
        actor_item.update({{"character_id", actor.character_id}});
        actor_item.update({{"expression", actor.expression}});
        actor_item.update({{"position", actor.position}});
        actors.push_back(std::move(actor_item));
    }

    return actors;
}
} // namespace manotete::game::data::script_json
