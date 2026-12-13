#include "manotete/game/ui/scene_adjacency.h"

#include <cstddef>
#include <string>
#include <vector>

namespace manotete::game::ui {
bool scene_has_candidates(const data::map &map_data, std::size_t scene_index) {
    for (std::size_t index = 0; index < map_data.scenes.size(); ++index) {
        if (index != scene_index &&
            !map_data.scene_is_adjacent(scene_index, index)) {
            return true;
        }
    }

    return false;
}

std::string scene_candidate_signature(const data::map &map_data,
                                      std::size_t scene_index) {
    std::string signature = map_data.id;
    signature += '|';
    signature += std::to_string(scene_index);
    signature += '|';
    signature += std::to_string(map_data.scenes.size());
    signature += '|';

    if (scene_index < map_data.scenes.size()) {
        for (int target : map_data.scenes.at(scene_index).adjacent) {
            signature += std::to_string(target);
            signature += ',';
        }
    }

    return signature;
}

std::vector<std::size_t> scene_candidate_indices(const data::map &map_data,
                                                 std::size_t scene_index) {
    std::vector<std::size_t> candidates;

    for (std::size_t index = 0; index < map_data.scenes.size(); ++index) {
        if (index == scene_index ||
            map_data.scene_is_adjacent(scene_index, index)) {
            continue;
        }

        candidates.push_back(index);
    }

    return candidates;
}
} // namespace manotete::game::ui
