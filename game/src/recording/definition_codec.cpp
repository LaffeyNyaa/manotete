#include "manotete/game/recording/definition_codec.h"

#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/game/data/model.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/recording/json_fields.h"

namespace manotete::game::recording::detail {
namespace {
using json = nlohmann::ordered_json;
using fields = json_fields;

data::scene to_model_scene(const scene_definition &value) {
    data::scene result;
    result.name = value.name;
    result.image = value.image;
    result.position = value.position;
    result.yaw = value.yaw;
    result.indoor_echo = value.indoor_echo;
    result.adjacent = value.adjacent;
    result.music_id = value.music_id;
    return result;
}

scene_definition from_model_scene(const data::scene &value) {
    scene_definition result;
    result.name = value.name;
    result.image = value.image;
    result.position = value.position;
    result.yaw = value.yaw;
    result.indoor_echo = value.indoor_echo;
    result.adjacent = value.adjacent;
    result.music_id = value.music_id;
    return result;
}

data::music_track to_model_music(const music_definition &value) {
    data::music_track result;
    result.id = value.id;
    result.name = value.name;
    result.rel = value.rel;
    result.gain = value.gain;
    result.global = value.global;
    return result;
}

music_definition from_model_music(const data::music_track &value) {
    music_definition result;
    result.id = value.id;
    result.name = value.name;
    result.rel = value.rel;
    result.gain = value.gain;
    result.global = value.global;
    return result;
}
} // namespace

definition_codec::json
definition_codec::scene_to_json(const scene_definition &value) {
    return data::model_json::scene_to_json(to_model_scene(value));
}

definition_codec::json
definition_codec::music_to_json(const music_definition &value) {
    return data::model_json::music_to_json(to_model_music(value));
}

bool definition_codec::scene_from_json(const json &value,
                                       scene_definition &out) {
    data::scene parsed;

    if (!data::model_json::scene_from_json(value, parsed)) {
        return false;
    }

    out = from_model_scene(parsed);
    return true;
}

bool definition_codec::music_from_json(const json &value,
                                       music_definition &out) {
    data::music_track parsed;

    if (!data::model_json::music_from_json(value, parsed)) {
        return false;
    }

    out = from_model_music(parsed);
    return true;
}

bool definition_codec::character_from_line(std::string_view line,
                                           character_definition &out) {
    const json root = json::parse(line.begin(), line.end(), nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return false;
    }

    data::character parsed;

    if (!data::model_json::character_record_from_json(root, parsed)) {
        return false;
    }

    character_definition result;
    result.id = std::move(parsed.id);
    result.name = std::move(parsed.name);
    result.color = parsed.color;
    result.humanoid = parsed.humanoid;
    result.expressions.reserve(parsed.expressions.size());

    for (data::expression &item : parsed.expressions) {
        play::expression expression_data;
        expression_data.name = std::move(item.name);
        expression_data.rel = std::move(item.sprite);
        expression_data.non_humanoid = item.non_humanoid;
        result.expressions.push_back(std::move(expression_data));
    }

    out = std::move(result);
    return true;
}
} // namespace manotete::game::recording::detail
