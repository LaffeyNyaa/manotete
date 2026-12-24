#include "manotete/game/recording/definition.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/model_json.h"
#include "manotete/game/recording/json_fields.h"
#include "manotete/game/recording/package_json_io.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"

namespace manotete::game::recording {
using recorder_detail::recorder_io;

struct definition_io {
    using json = nlohmann::ordered_json;
    using fields = json_fields;

    // -1 is the contract value for "no spawn scene" in the package JSON on
    // disk; in memory the field is an empty optional.
    static constexpr std::int32_t no_spawn_scene_json = -1;

    static data::scene to_model_scene(const scene_definition &value) {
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

    static scene_definition from_model_scene(const data::scene &value) {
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

    static data::music_track to_model_music(const music_definition &value) {
        data::music_track result;
        result.id = value.id;
        result.name = value.name;
        result.rel = value.rel;
        result.gain = value.gain;
        result.global = value.global;
        return result;
    }

    static music_definition from_model_music(const data::music_track &value) {
        music_definition result;
        result.id = value.id;
        result.name = value.name;
        result.rel = value.rel;
        result.gain = value.gain;
        result.global = value.global;
        return result;
    }

    static json scene_to_json(const scene_definition &value) {
        return data::model_json::scene_to_json(to_model_scene(value));
    }

    static json music_to_json(const music_definition &value) {
        return data::model_json::music_to_json(to_model_music(value));
    }

    static bool scene_from_json(const json &value, scene_definition &out) {
        data::scene parsed;

        if (!data::model_json::scene_from_json(value, parsed)) {
            return false;
        }

        out = from_model_scene(parsed);
        return true;
    }

    static bool music_from_json(const json &value, music_definition &out) {
        data::music_track parsed;

        if (!data::model_json::music_from_json(value, parsed)) {
            return false;
        }

        out = from_model_music(parsed);
        return true;
    }

    static bool character_from_line(std::string_view line,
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

    template <typename definition, typename parse_fn>
    static bool read_definition_list(const json &root, std::string_view key,
                                     std::vector<definition> &out,
                                     parse_fn parse) {
        const auto items = root.find(key);

        if (items == root.end()) {
            return true;
        }

        if (!items->is_array()) {
            return false;
        }

        out.reserve(items->size());

        for (const json &item : *items) {
            definition value;

            if (!parse(item, value)) {
                return false;
            }

            out.push_back(std::move(value));
        }

        return true;
    }
};

using json = definition_io::json;
using fields = definition_io::fields;

std::string definition::asset_path(const std::string &directory,
                                   const std::string &rel) {
    return engine::platform::file::join({
        .directory = engine::platform::file::join(
            {.directory = directory, .name = assets_name}),
        .name = rel,
    });
}

std::string definition::voice_path(const std::string &directory,
                                   const std::string &rel) {
    return engine::platform::file::join({
        .directory = engine::platform::file::join(
            {.directory = directory, .name = voices_name}),
        .name = rel,
    });
}

bool definition::read_map_definition(const std::string &directory,
                                     map_definition &out, std::string &error) {
    error.clear();

    package_json_io io;
    json root;

    if (!io.read_json(directory, map_name, root, &error)) {
        return false;
    }

    map_definition result;

    std::int32_t spawn_scene = definition_io::no_spawn_scene_json;

    if (!fields::read_string(root, "id", result.id) ||
        !fields::read_string(root, "name", result.name) ||
        !fields::read_string(root, "thumbnail", result.thumbnail) ||
        !fields::read_int(root, "spawn_scene", spawn_scene) ||
        !definition_io::read_definition_list(root, "scenes", result.scenes,
                                             definition_io::scene_from_json) ||
        !definition_io::read_definition_list(root, "musics", result.musics,
                                             definition_io::music_from_json)) {
        return recorder_io::fail(error, engine::i18n::key::packageErrorFormat);
    }

    if (spawn_scene >= 0) {
        result.spawn_scene = spawn_scene;
    } else {
        result.spawn_scene = std::nullopt;
    }

    out = std::move(result);
    return true;
}

bool definition::write_map_definition(const std::string &directory,
                                      const map_definition &value,
                                      std::string &error) {
    error.clear();

    json root;
    root.update({{"id", value.id}});
    root.update({{"name", value.name}});
    root.update({{"thumbnail", value.thumbnail}});

    // -1 is the contract value for "no spawn scene" in the package JSON.
    root.update({
        {
            "spawn_scene",
            value.spawn_scene.value_or(definition_io::no_spawn_scene_json),
        },
    });

    json scenes = json::array();

    std::ranges::transform(value.scenes, std::back_inserter(scenes),
                           definition_io::scene_to_json);

    root.update({{"scenes", std::move(scenes)}});

    json musics = json::array();

    std::ranges::transform(value.musics, std::back_inserter(musics),
                           definition_io::music_to_json);

    root.update({{"musics", std::move(musics)}});

    package_json_io io;
    return io.write_json(directory, map_name, root, &error);
}

bool definition::append_character_definition(const std::string &directory,
                                             const character_definition &value,
                                             std::string &error) {
    error.clear();

    json root;
    root.update({{"id", value.id}});
    root.update({{"name", value.name}});
    root.update({{"color", data::model_json::color_to_json(value.color)}});

    json expressions = json::array();

    std::ranges::transform(value.expressions, std::back_inserter(expressions),
                           [](const play::expression &expression_data) {
                               return data::model_json::expression_to_json({
                                   .name = expression_data.name,
                                   .sprite = expression_data.rel,
                                   .non_humanoid = expression_data.non_humanoid,
                               });
                           });

    root.update({{"expressions", std::move(expressions)}});

    package_json_io io;

    if (!io.ensure_directory(directory, &error)) {
        return false;
    }

    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = characters_name});

    if (!recorder_io::append_line(path, root.dump() + "\n")) {
        return recorder_io::fail(error, engine::i18n::key::packageErrorSave);
    }

    return true;
}

bool definition::read_character_definitions(
    const std::string &directory, std::vector<character_definition> &out,
    std::string &error) {
    error.clear();
    out.clear();

    const std::string path = engine::platform::file::join(
        {.directory = directory, .name = characters_name});

    if (!engine::platform::file::file_io::exists(path)) {
        return true;
    }

    std::vector<std::string> lines;

    if (!recorder_io::read_lines(path, lines)) {
        return recorder_io::fail(error, engine::i18n::key::packageErrorOpen);
    }

    const std::size_t final_line = recorder_io::last_content_line(lines);
    std::vector<character_definition> result;

    for (std::size_t index = 0; index < lines.size(); ++index) {
        if (lines.at(index).empty()) {
            continue;
        }

        character_definition definition;

        if (!definition_io::character_from_line(lines.at(index), definition)) {
            if (index == final_line) {
                break;
            }

            return recorder_io::fail(error,
                                     engine::i18n::key::packageErrorFormat);
        }

        result.push_back(std::move(definition));
    }

    out = std::move(result);
    return true;
}
} // namespace manotete::game::recording
