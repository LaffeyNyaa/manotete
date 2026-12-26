#include "manotete/game/data/scene_entry_parser.h"

#include <cstddef>
#include <string>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/data/json_fields.h"

namespace manotete::game::data::detail {
namespace {
using json = nlohmann::ordered_json;
using fields = json_field_reader;
} // namespace

void scene_entry_parser::parse(const json &item, map &map_data,
                               std::vector<adjacency_edge> &edges) {
    const auto scene_name = item.find("name");

    const int scene_index = map_data.scene_add(
        scene_name != item.end() && scene_name->is_string()
            ? scene_name->get<std::string>()
            : std::string(engine::i18n::tr(engine::i18n::key::labelScene)),
        {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});

    if (scene_index < 0) {
        return;
    }

    scene &scene_data =
        map_data.scenes.at(static_cast<std::size_t>(scene_index));

    fields::read_string(item, "image", scene_data.image);

    if (const auto position = item.find("position"); position != item.end() &&
                                                     position->is_array() &&
                                                     position->size() == 3) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const json &value = (*position).at(axis);

            scene_data.position.at(axis) =
                value.is_number() ? static_cast<float>(value.get<double>())
                                  : 0.0F;
        }
    }

    fields::read_number(item, "yaw", scene_data.yaw);
    fields::read_boolean(item, "indoor_echo", scene_data.indoor_echo);
    fields::read_string(item, "music_id", scene_data.music_id);

    const auto adjacent = item.find("adjacent");

    if (adjacent == item.end() || !adjacent->is_array()) {
        return;
    }

    for (const json &value : *adjacent) {
        if (!value.is_number()) {
            continue;
        }

        const int other_index = value.get<int>();

        if (other_index < 0 || other_index == scene_index) {
            continue;
        }

        edges.push_back({
            .scene_index = static_cast<std::size_t>(scene_index),
            .other_index = other_index,
        });
    }
}
} // namespace manotete::game::data::detail
