#include "manotete/game/data/model_json.h"

#include <array>
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/model.h"

namespace manotete::game::data {
using json = model_json::json;

namespace {
using fields = json_field_reader;

struct model_json_reader {
    static bool read_float_array(const json &object, std::string_view key,
                                 std::array<float, 3> &out);

    static bool read_int_array(const json &object, std::string_view key,
                               std::vector<int> &out);

    static json expressions_to_json(const std::vector<expression> &items);
};

bool model_json_reader::read_float_array(const json &object,
                                         std::string_view key,
                                         std::array<float, 3> &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_array() || value->size() < out.size()) {
        return false;
    }

    for (std::size_t index = 0; index < out.size(); ++index) {
        if (!(*value).at(index).is_number()) {
            return false;
        }

        out.at(index) = static_cast<float>((*value).at(index).get<double>());
    }

    return true;
}

bool model_json_reader::read_int_array(const json &object, std::string_view key,
                                       std::vector<int> &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_array()) {
        return false;
    }

    out.reserve(value->size());

    for (const json &item : *value) {
        if (!item.is_number_integer()) {
            return false;
        }

        out.push_back(fields::clamped_int(item));
    }

    return true;
}

json model_json_reader::expressions_to_json(
    const std::vector<expression> &items) {
    json expressions = json::array();

    std::ranges::transform(items, std::back_inserter(expressions),
                           [](const expression &item) {
                               return model_json::expression_to_json({
                                   .name = item.name,
                                   .sprite = item.sprite,
                                   .non_humanoid = item.non_humanoid,
                               });
                           });

    return expressions;
}
} // namespace

json model_json::color_to_json(const std::array<std::uint8_t, 3> &color) {
    return json::array({
        static_cast<int>(color.at(0)),
        static_cast<int>(color.at(1)),
        static_cast<int>(color.at(2)),
    });
}

json model_json::scene_to_json(const scene &value) {
    json item;
    item.update({{"name", value.name}});
    item.update({{"image", value.image}});

    const json position = json::array({
        value.position.at(0),
        value.position.at(1),
        value.position.at(2),
    });

    item.update({{"position", position}});
    item.update({{"yaw", value.yaw}});
    item.update({{"indoor_echo", value.indoor_echo}});
    item.update({{"adjacent", value.adjacent}});
    item.update({{"music_id", value.music_id}});
    return item;
}

bool model_json::scene_from_json(const json &value, scene &out) {
    if (!value.is_object()) {
        return false;
    }

    scene result;

    if (!fields::read_string(value, "name", result.name) ||
        !fields::read_string(value, "image", result.image) ||
        !model_json_reader::read_float_array(value, "position",
                                             result.position) ||
        !fields::read_number(value, "yaw", result.yaw) ||
        !fields::read_boolean(value, "indoor_echo", result.indoor_echo) ||
        !model_json_reader::read_int_array(value, "adjacent",
                                           result.adjacent) ||
        !fields::read_string(value, "music_id", result.music_id)) {
        return false;
    }

    out = std::move(result);
    return true;
}

json model_json::music_to_json(const music_track &value) {
    json item;
    item.update({{"id", value.id}});
    item.update({{"name", value.name}});
    item.update({{"rel", value.rel}});
    item.update({{"gain", value.gain}});
    item.update({{"global", value.global}});
    return item;
}

bool model_json::music_from_json(const json &value, music_track &out) {
    if (!value.is_object()) {
        return false;
    }

    music_track result;

    if (!fields::read_string(value, "id", result.id) ||
        !fields::read_string(value, "name", result.name) ||
        !fields::read_string(value, "rel", result.rel) ||
        !fields::read_number(value, "gain", result.gain) ||
        !fields::read_boolean(value, "global", result.global)) {
        return false;
    }

    out = std::move(result);
    return true;
}

json model_json::expression_to_json(const expression_entry &value) {
    json item;
    item.update({{"name", std::string(value.name)}});
    item.update({{"sprite", std::string(value.sprite)}});
    item.update({{"non_humanoid", value.non_humanoid}});
    return item;
}

bool model_json::expression_from_json(const json &value,
                                      bool default_non_humanoid,
                                      expression &out) {
    if (!value.is_object()) {
        return false;
    }

    const auto name = value.find("name");
    const auto sprite = value.find("sprite");

    if (name == value.end() || !name->is_string() || sprite == value.end() ||
        !sprite->is_string()) {
        return false;
    }

    expression result;
    result.name = name->get<std::string>();
    result.sprite = sprite->get<std::string>();
    result.non_humanoid = default_non_humanoid;

    if (!fields::read_boolean(value, "non_humanoid", result.non_humanoid)) {
        return false;
    }

    out = std::move(result);
    return true;
}

json model_json::character_to_json(const character &value) {
    json root;
    root.update({{"id", value.id}});
    root.update({{"name", value.name}});
    root.update({{"color", model_json::color_to_json(value.color)}});
    root.update({{"gender", static_cast<int>(value.gender)}});
    root.update({{"tts_language", static_cast<int>(value.speech_language)}});
    root.update({{"voice", value.voice}});
    root.update({{"fish_audio_voice", value.fish_audio_voice}});
    root.update({{"persona", value.persona}});

    root.update({
        {
            "expressions",
            model_json_reader::expressions_to_json(value.expressions),
        },
    });

    json terms = json::array();

    std::ranges::transform(value.terms, std::back_inserter(terms),
                           [](const term &term_data) {
                               json item;
                               item.update({{"source", term_data.source}});
                               item.update({{"target", term_data.target}});
                               return item;
                           });

    root.update({{"terms", std::move(terms)}});

    json presets = json::array();

    for (const preset &preset_data : value.presets) {
        if (presets.size() >= max_presets) {
            break;
        }

        json item;
        item.update({{"name", preset_data.name}});
        item.update({{"text", preset_data.text}});
        item.update({{"voice", preset_data.voice}});
        presets.push_back(std::move(item));
    }

    root.update({{"presets", std::move(presets)}});
    return root;
}

bool model_json::character_record_from_json(const json &root, character &out) {
    if (!root.is_object()) {
        return false;
    }

    const auto id = root.find("id");
    const auto name = root.find("name");

    if (id == root.end() || !id->is_string() || name == root.end() ||
        !name->is_string()) {
        return false;
    }

    character result;
    result.id = id->get<std::string>();
    result.name = name->get<std::string>();

    if (const auto color = root.find("color");
        color != root.end() && color->is_array()) {
        for (std::size_t channel = 0;
             channel < result.color.size() && channel < color->size();
             ++channel) {
            result.color.at(channel) =
                fields::clamped_byte((*color).at(channel));
        }
    }

    if (!fields::read_boolean(root, "humanoid", result.humanoid)) {
        return false;
    }

    if (const auto expressions = root.find("expressions");
        expressions != root.end()) {
        if (!expressions->is_array()) {
            return false;
        }

        result.expressions.reserve(expressions->size());

        for (const json &item : *expressions) {
            expression parsed;

            if (!model_json::expression_from_json(item, !result.humanoid,
                                                  parsed)) {
                return false;
            }

            result.expressions.push_back(std::move(parsed));
        }
    }

    out = std::move(result);
    return true;
}
} // namespace manotete::game::data
