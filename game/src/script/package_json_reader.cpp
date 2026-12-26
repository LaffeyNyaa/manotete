#include "manotete/game/script/package_json_reader.h"

#include <optional>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_json.h"

namespace manotete::game::script::detail {
namespace {
using json = nlohmann::ordered_json;
using fields = data::json_field_reader;
} // namespace

void package_json_reader::read_line(const json &line_item,
                                    data::script_document &result,
                                    int scene_index,
                                    data::script_scene_entry &entry) {
    std::string text_value;
    fields::read_string(line_item, "text", text_value);

    const std::optional<int> line_index = result.line_add(
        static_cast<std::size_t>(scene_index), std::move(text_value));

    if (!line_index) {
        return;
    }

    data::script_line &line =
        entry.lines.at(static_cast<std::size_t>(*line_index));

    line = data::script_json::line_from_json(line_item);
    line.actors = data::script_json::actors_from_json(line_item);
}

void package_json_reader::read_scenes(const json &scenes,
                                      data::script_document &result) {
    for (const json &scene_item : scenes) {
        if (!scene_item.is_object()) {
            continue;
        }

        std::string scene_name(engine::i18n::tr(engine::i18n::key::labelScene));

        fields::read_string(scene_item, "name", scene_name);

        const std::optional<int> map_scene =
            data::script_json::map_scene_from_json(scene_item);

        const int scene_index =
            result.scene_add(std::move(scene_name), map_scene);

        data::script_scene_entry &entry =
            result.scenes.at(static_cast<std::size_t>(scene_index));

        entry.indoor_echo = data::script_json::indoor_echo_from_json(scene_item)
                                .value_or(false);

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
} // namespace manotete::game::script::detail
