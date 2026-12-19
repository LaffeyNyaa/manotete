#include "manotete/game/recording/definition.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/recording/json_fields.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"

namespace manotete::game::recording {
using recorder_detail::append_line;
using recorder_detail::fail;
using recorder_detail::last_content_line;
using recorder_detail::read_lines;

namespace {
namespace fs = std::filesystem;

using json = nlohmann::ordered_json;
namespace fields = json_fields;

// -1 is the contract value for "no spawn scene" in the package JSON on disk;
// in memory the field is an empty optional.
constexpr std::int32_t no_spawn_scene_json = -1;

bool read_float_array(const json &object, std::string_view key,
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

bool read_int_array(const json &object, std::string_view key,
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

json scene_to_json(const scene_definition &value) {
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

json music_to_json(const music_definition &value) {
    json item;
    item.update({{"id", value.id}});
    item.update({{"name", value.name}});
    item.update({{"rel", value.rel}});
    item.update({{"gain", value.gain}});
    item.update({{"global", value.global}});
    return item;
}

bool scene_from_json(const json &value, scene_definition &out) {
    if (!value.is_object()) {
        return false;
    }

    scene_definition result;

    if (!fields::read_string(value, "name", result.name) ||
        !fields::read_string(value, "image", result.image) ||
        !read_float_array(value, "position", result.position) ||
        !fields::read_number(value, "yaw", result.yaw) ||
        !fields::read_boolean(value, "indoor_echo", result.indoor_echo) ||
        !read_int_array(value, "adjacent", result.adjacent) ||
        !fields::read_string(value, "music_id", result.music_id)) {
        return false;
    }

    out = std::move(result);
    return true;
}

bool music_from_json(const json &value, music_definition &out) {
    if (!value.is_object()) {
        return false;
    }

    music_definition result;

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

bool character_from_line(std::string_view line, character_definition &out) {
    const json root = json::parse(line.begin(), line.end(), nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return false;
    }

    const auto id = root.find("id");
    const auto name = root.find("name");

    if (id == root.end() || !id->is_string() || name == root.end() ||
        !name->is_string()) {
        return false;
    }

    character_definition result;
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
            if (!item.is_object()) {
                return false;
            }

            const auto expression_name = item.find("name");
            const auto sprite = item.find("sprite");

            if (expression_name == item.end() ||
                !expression_name->is_string() || sprite == item.end() ||
                !sprite->is_string()) {
                return false;
            }

            play::expression expression_data;
            expression_data.name = expression_name->get<std::string>();
            expression_data.rel = sprite->get<std::string>();

            expression_data.non_humanoid = !result.humanoid;

            if (!fields::read_boolean(item, "non_humanoid",
                                      expression_data.non_humanoid)) {
                return false;
            }

            result.expressions.push_back(std::move(expression_data));
        }
    }

    out = std::move(result);
    return true;
}
} // namespace

std::string asset_path(const std::string &directory, const std::string &rel) {
    return engine::platform::file::join({
        .directory = engine::platform::file::join(
            {.directory = directory, .name = assets_name}),
        .name = rel,
    });
}

std::string voice_path(const std::string &directory, const std::string &rel) {
    return engine::platform::file::join({
        .directory = engine::platform::file::join(
            {.directory = directory, .name = voices_name}),
        .name = rel,
    });
}

bool read_map_definition(const std::string &directory, map_definition &out,
                         std::string &error) {
    error.clear();

    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = map_name});

    if (!engine::platform::file::exists(path)) {
        return fail(error, engine::i18n::key::packageErrorOpen);
    }

    std::string text;

    try {
        text = engine::platform::file::read_text(path);
    } catch (const std::exception &) {
        return fail(error, engine::i18n::key::packageErrorOpen);
    }

    const json root = json::parse(text, nullptr, false);

    if (root.is_discarded() || !root.is_object()) {
        return fail(error, engine::i18n::key::packageErrorFormat);
    }

    map_definition result;

    std::int32_t spawn_scene = no_spawn_scene_json;

    if (!fields::read_string(root, "id", result.id) ||
        !fields::read_string(root, "name", result.name) ||
        !fields::read_string(root, "thumbnail", result.thumbnail) ||
        !fields::read_int(root, "spawn_scene", spawn_scene)) {
        return fail(error, engine::i18n::key::packageErrorFormat);
    }

    if (spawn_scene >= 0) {
        result.spawn_scene = spawn_scene;
    } else {
        result.spawn_scene = std::nullopt;
    }

    if (const auto scenes = root.find("scenes"); scenes != root.end()) {
        if (!scenes->is_array()) {
            return fail(error, engine::i18n::key::packageErrorFormat);
        }

        result.scenes.reserve(scenes->size());

        for (const json &item : *scenes) {
            scene_definition scene_data;

            if (!scene_from_json(item, scene_data)) {
                return fail(error, engine::i18n::key::packageErrorFormat);
            }

            result.scenes.push_back(std::move(scene_data));
        }
    }

    if (const auto musics = root.find("musics"); musics != root.end()) {
        if (!musics->is_array()) {
            return fail(error, engine::i18n::key::packageErrorFormat);
        }

        result.musics.reserve(musics->size());

        for (const json &item : *musics) {
            music_definition music_data;

            if (!music_from_json(item, music_data)) {
                return fail(error, engine::i18n::key::packageErrorFormat);
            }

            result.musics.push_back(std::move(music_data));
        }
    }

    out = std::move(result);
    return true;
}

bool write_map_definition(const std::string &directory,
                          const map_definition &value, std::string &error) {
    error.clear();

    json root;
    root.update({{"id", value.id}});
    root.update({{"name", value.name}});
    root.update({{"thumbnail", value.thumbnail}});

    // -1 is the contract value for "no spawn scene" in the package JSON.
    root.update(
        {{"spawn_scene", value.spawn_scene.value_or(no_spawn_scene_json)}});

    json scenes = json::array();

    std::ranges::transform(value.scenes, std::back_inserter(scenes),
                           scene_to_json);

    root.update({{"scenes", std::move(scenes)}});

    json musics = json::array();

    std::ranges::transform(value.musics, std::back_inserter(musics),
                           music_to_json);

    root.update({{"musics", std::move(musics)}});

    std::error_code code;

    fs::create_directories(engine::platform::file::native_path(directory),
                           code);

    if (code) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = map_name});

    try {
        engine::platform::file::write_atomic_text(path, root.dump(2));
    } catch (const std::exception &) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    return true;
}

bool append_character_definition(const std::string &directory,
                                 const character_definition &value,
                                 std::string &error) {
    error.clear();

    json root;
    root.update({{"id", value.id}});
    root.update({{"name", value.name}});

    const json color = json::array({
        static_cast<int>(value.color.at(0)),
        static_cast<int>(value.color.at(1)),
        static_cast<int>(value.color.at(2)),
    });

    root.update({{"color", color}});

    json expressions = json::array();

    std::ranges::transform(
        value.expressions, std::back_inserter(expressions),
        [](const play::expression &expression_data) {
            json item;
            item.update({{"name", expression_data.name}});
            item.update({{"sprite", expression_data.rel}});
            item.update({{"non_humanoid", expression_data.non_humanoid}});
            return item;
        });

    root.update({{"expressions", std::move(expressions)}});

    std::error_code code;

    fs::create_directories(engine::platform::file::native_path(directory),
                           code);

    if (code) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = characters_name});

    if (!append_line(path, root.dump() + "\n")) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    return true;
}

bool read_character_definitions(const std::string &directory,
                                std::vector<character_definition> &out,
                                std::string &error) {
    error.clear();
    out.clear();

    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = characters_name});

    if (!engine::platform::file::exists(path)) {
        return true;
    }

    std::vector<std::string> lines;

    if (!read_lines(path, lines)) {
        return fail(error, engine::i18n::key::packageErrorOpen);
    }

    const std::size_t final_line = last_content_line(lines);
    std::vector<character_definition> result;

    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (lines.at(index).empty()) {
            continue;
        }

        character_definition definition;

        if (!character_from_line(lines.at(index), definition)) {
            if (index == final_line) {
                break;
            }

            return fail(error, engine::i18n::key::packageErrorFormat);
        }

        result.push_back(std::move(definition));
    }

    out = std::move(result);
    return true;
}
} // namespace manotete::game::recording
