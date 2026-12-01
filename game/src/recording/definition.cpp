#include "mano/game/recording/definition.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/game/recording/paths.h"

namespace mano::game::recording {

namespace {

namespace fs = std::filesystem;

using json = nlohmann::ordered_json;

bool fail(std::string &error, std::string_view key) {
    error = std::string(engine::i18n::tr(key));
    return false;
}

int clamped_int(const json &value) {
    if (!value.is_number_integer()) {
        return 0;
    }

    std::int64_t number = 0;

    if (value.is_number_unsigned()) {
        number = static_cast<std::int64_t>(value.get<std::uint64_t>());
    } else {
        number = value.get<std::int64_t>();
    }

    const auto minimum =
        static_cast<std::int64_t>(std::numeric_limits<int>::min());

    const auto maximum =
        static_cast<std::int64_t>(std::numeric_limits<int>::max());

    if (number < minimum) {
        return std::numeric_limits<int>::min();
    }

    if (number > maximum) {
        return std::numeric_limits<int>::max();
    }

    return static_cast<int>(number);
}

std::uint8_t clamped_byte(const json &value) {
    if (!value.is_number_integer()) {
        return 0;
    }

    std::int64_t number = 0;

    if (value.is_number_unsigned()) {
        number = static_cast<std::int64_t>(value.get<std::uint64_t>());
    } else {
        number = value.get<std::int64_t>();
    }

    if (number < 0) {
        return 0;
    }

    if (number > 255) {
        return 255;
    }

    return static_cast<std::uint8_t>(number);
}

bool read_string(const json &object, const char *key, std::string &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_string()) {
        return false;
    }

    out = value->get<std::string>();
    return true;
}

bool read_int(const json &object, const char *key, int &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_number_integer()) {
        return false;
    }

    out = clamped_int(*value);
    return true;
}

bool read_float(const json &object, const char *key, float &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_number()) {
        return false;
    }

    out = static_cast<float>(value->get<double>());
    return true;
}

bool read_boolean(const json &object, const char *key, bool &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_boolean()) {
        return false;
    }

    out = value->get<bool>();
    return true;
}

bool read_float_array(const json &object, const char *key,
                      std::array<float, 3> &out) {
    const auto value = object.find(key);

    if (value == object.end()) {
        return true;
    }

    if (!value->is_array() || value->size() < out.size()) {
        return false;
    }

    for (std::size_t index = 0; index < out.size(); ++index) {
        if (!(*value)[index].is_number()) {
            return false;
        }

        out[index] = static_cast<float>((*value)[index].get<double>());
    }

    return true;
}

bool read_int_array(const json &object, const char *key,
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

        out.push_back(clamped_int(item));
    }

    return true;
}

json scene_to_json(const scene_definition &value) {
    json item;
    item["name"] = value.name;
    item["image"] = value.image;

    item["position"] =
        json::array({value.position[0], value.position[1], value.position[2]});

    item["yaw"] = value.yaw;
    item["indoor_echo"] = value.indoor_echo;
    item["adjacent"] = value.adjacent;
    item["music_id"] = value.music_id;
    return item;
}

json music_to_json(const music_definition &value) {
    json item;
    item["id"] = value.id;
    item["name"] = value.name;
    item["rel"] = value.rel;
    item["gain"] = value.gain;
    item["global"] = value.global;
    return item;
}

bool scene_from_json(const json &value, scene_definition &out) {
    if (!value.is_object()) {
        return false;
    }

    scene_definition result;

    if (!read_string(value, "name", result.name) ||
        !read_string(value, "image", result.image) ||
        !read_float_array(value, "position", result.position) ||
        !read_float(value, "yaw", result.yaw) ||
        !read_boolean(value, "indoor_echo", result.indoor_echo) ||
        !read_int_array(value, "adjacent", result.adjacent) ||
        !read_string(value, "music_id", result.music_id)) {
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

    if (!read_string(value, "id", result.id) ||
        !read_string(value, "name", result.name) ||
        !read_string(value, "rel", result.rel) ||
        !read_float(value, "gain", result.gain) ||
        !read_boolean(value, "global", result.global)) {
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
            result.color[channel] = clamped_byte((*color)[channel]);
        }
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
            result.expressions.push_back(std::move(expression_data));
        }
    }

    out = std::move(result);
    return true;
}

bool read_lines(const std::string &path, std::vector<std::string> &out) {
    std::ifstream stream(engine::platform::file::native_path(path),
                         std::ios::binary);

    if (!stream.is_open()) {
        return false;
    }

    std::string line;

    while (std::getline(stream, line)) {
        out.push_back(std::move(line));
    }

    return !stream.bad();
}

std::size_t last_content_line(const std::vector<std::string> &lines) {
    for (std::size_t index = lines.size(); index > 0; --index) {
        if (!lines[index - 1].empty()) {
            return index - 1;
        }
    }

    return lines.size();
}

} // namespace

std::string asset_path(const std::string &directory, const std::string &rel) {
    return engine::platform::file::join(
        engine::platform::file::join(directory, assets_name), rel);
}

std::string voice_path(const std::string &directory, const std::string &rel) {
    return engine::platform::file::join(
        engine::platform::file::join(directory, voices_name), rel);
}

bool read_map_definition(const std::string &directory, map_definition &out,
                         std::string &error) {
    error.clear();

    const std::string path = engine::platform::file::join(directory, map_name);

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

    if (!read_string(root, "id", result.id) ||
        !read_string(root, "name", result.name) ||
        !read_string(root, "thumbnail", result.thumbnail) ||
        !read_int(root, "spawn_scene", result.spawn_scene)) {
        return fail(error, engine::i18n::key::packageErrorFormat);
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
    root["id"] = value.id;
    root["name"] = value.name;
    root["thumbnail"] = value.thumbnail;
    root["spawn_scene"] = value.spawn_scene;

    json scenes = json::array();

    for (const scene_definition &scene_data : value.scenes) {
        scenes.push_back(scene_to_json(scene_data));
    }

    root["scenes"] = std::move(scenes);

    json musics = json::array();

    for (const music_definition &music_data : value.musics) {
        musics.push_back(music_to_json(music_data));
    }

    root["musics"] = std::move(musics);

    std::error_code code;

    fs::create_directories(engine::platform::file::native_path(directory),
                           code);

    if (code) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    const std::string path = engine::platform::file::join(directory, map_name);

    if (!engine::platform::file::write_text(path, root.dump(2))) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    return true;
}

bool append_character_definition(const std::string &directory,
                                 const character_definition &value,
                                 std::string &error) {
    error.clear();

    json root;
    root["id"] = value.id;
    root["name"] = value.name;

    root["color"] = json::array({static_cast<int>(value.color[0]),
                                 static_cast<int>(value.color[1]),
                                 static_cast<int>(value.color[2])});

    json expressions = json::array();

    for (const play::expression &expression_data : value.expressions) {
        json item;
        item["name"] = expression_data.name;
        item["sprite"] = expression_data.rel;
        expressions.push_back(std::move(item));
    }

    root["expressions"] = std::move(expressions);

    std::error_code code;

    fs::create_directories(engine::platform::file::native_path(directory),
                           code);

    if (code) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    const std::string path =
        engine::platform::file::join(directory, characters_name);

    std::ofstream stream(engine::platform::file::native_path(path),
                         std::ios::binary | std::ios::app);

    if (!stream.is_open()) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    stream << root.dump() << '\n';
    stream.flush();

    if (!stream) {
        return fail(error, engine::i18n::key::packageErrorSave);
    }

    return true;
}

bool read_character_definitions(const std::string &directory,
                                std::vector<character_definition> &out,
                                std::string &error) {
    error.clear();
    out.clear();

    const std::string path =
        engine::platform::file::join(directory, characters_name);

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
        if (lines[index].empty()) {
            continue;
        }

        character_definition definition;

        if (!character_from_line(lines[index], definition)) {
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

} // namespace mano::game::recording
