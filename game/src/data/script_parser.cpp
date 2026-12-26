#include "manotete/game/data/script_parser.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/entity_paths.h"
#include "manotete/game/data/json_fields.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_json.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/game/data/storage_json.h"

namespace manotete::game::data::detail {
namespace {
using json = nlohmann::ordered_json;
using fields = json_field_reader;

script_document reset_script(std::string_view id) {
    script_document script_data;
    script_data.id = std::string(id);

    script_data.name =
        std::string(engine::i18n::tr(engine::i18n::key::scriptNew));

    return script_data;
}
} // namespace

struct script_parser::impl {
    static void parse_script_line(const json &line_item,
                                  script_document &script_data,
                                  script_scene_entry &entry, int scene_index);

    static void parse_script_scene(const json &scene_item,
                                   script_document &script_data,
                                   const map *echo_map, bool &legacy_echo);
};

bool script_parser::parse_script(store &data, const std::string &directory,
                                 std::string_view name) {
    const std::optional<json> document =
        storage_detail::read_document(directory, "script.json");

    if (!document) {
        return false;
    }

    const json &root = *document;

    script_document script_data = reset_script(name);

    std::string stored_id;
    fields::read_string(root, "id", stored_id);
    fields::read_string(root, "name", script_data.name);
    fields::read_string(root, "map_id", script_data.map_id);

    script_snapshot_io::script_snapshot_load(data, script_data);

    const map *echo_map = script_data.snapshot.bound_map.has_value()
                              ? &*script_data.snapshot.bound_map
                              : nullptr;

    if (echo_map == nullptr && !script_data.map_id.empty()) {
        const auto found =
            std::ranges::find(data.maps(), script_data.map_id, &map::id);

        if (found != data.maps().end()) {
            echo_map = &*found;
        }
    }

    bool legacy_echo = false;

    if (const auto scenes = root.find("scenes");
        scenes != root.end() && scenes->is_array()) {
        for (const json &scene_item : *scenes) {
            impl::parse_script_scene(scene_item, script_data, echo_map,
                                     legacy_echo);
        }
    }

    if (legacy_echo || (!stored_id.empty() && stored_id != name)) {
        entity_paths::rewrite_script_voice_paths(
            script_data, {stored_id, std::string(name)});

        // The snapshot sidecars carry the same folder prefix, so the repair
        // rewrites them too instead of waiting for the next edit.
        std::ignore =
            script_snapshot_io::script_snapshot_write(data, script_data);

        const script_document &stored = script_data;
        std::ignore = data.script_save(stored);
    }

    data.scripts().push_back(std::move(script_data));
    return true;
}

void script_parser::impl::parse_script_line(const json &line_item,
                                            script_document &script_data,
                                            script_scene_entry &entry,
                                            int scene_index) {
    if (!line_item.is_object()) {
        return;
    }

    std::string text_value;
    fields::read_string(line_item, "text", text_value);

    const std::optional<int> line_index = script_data.line_add(
        static_cast<std::size_t>(scene_index), std::move(text_value));

    if (!line_index) {
        return;
    }

    script_line &line = entry.lines.at(static_cast<std::size_t>(*line_index));
    line = script_json::line_from_json(line_item);
    line.actors = script_json::actors_from_json(line_item);
}

void script_parser::impl::parse_script_scene(const json &scene_item,
                                             script_document &script_data,
                                             const map *echo_map,
                                             bool &legacy_echo) {
    if (!scene_item.is_object()) {
        return;
    }

    std::string scene_name(engine::i18n::tr(engine::i18n::key::labelScene));
    fields::read_string(scene_item, "name", scene_name);

    const std::optional<int> map_scene =
        script_json::map_scene_from_json(scene_item);

    const int scene_index =
        script_data.scene_add(std::move(scene_name), map_scene);

    script_scene_entry &entry =
        script_data.scenes.at(static_cast<std::size_t>(scene_index));

    const std::optional<bool> stored_echo =
        script_json::indoor_echo_from_json(scene_item);

    if (!stored_echo.has_value()) {
        legacy_echo = true;
    }

    entry.indoor_echo =
        stored_echo.value_or(map_scene_echo(echo_map, entry.map_scene));

    const auto lines = scene_item.find("lines");

    if (lines == scene_item.end() || !lines->is_array()) {
        return;
    }

    for (const json &line_item : *lines) {
        parse_script_line(line_item, script_data, entry, scene_index);
    }
}
} // namespace manotete::game::data::detail
