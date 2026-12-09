#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "manotete/game/core/state.h"

namespace manotete::game::ui {

/** Whether a scene other than `scene_index` can still be linked to it. */
inline bool scene_has_candidates(const data::map &map_data,
                                 std::size_t scene_index) {
    for (std::size_t index = 0; index < map_data.scenes.size(); ++index) {
        if (index != scene_index &&
            !map_data.scene_is_adjacent(scene_index, index)) {
            return true;
        }
    }

    return false;
}

/** Cheap signature of the only data the candidate list depends on. */
inline std::string scene_candidate_signature(const data::map &map_data,
                                             std::size_t scene_index) {
    std::string signature = map_data.id;
    signature += '|';
    signature += std::to_string(scene_index);
    signature += '|';
    signature += std::to_string(map_data.scenes.size());
    signature += '|';

    if (scene_index < map_data.scenes.size()) {
        for (int target : map_data.scenes[scene_index].adjacent) {
            signature += std::to_string(target);
            signature += ',';
        }
    }

    return signature;
}

/** Scenes that can still be linked to `scene_index`. */
inline std::vector<std::size_t>
scene_candidate_indices(const data::map &map_data, std::size_t scene_index) {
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
