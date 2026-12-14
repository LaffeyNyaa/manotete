#ifndef MANOTETE_GAME_UI_SCENE_ADJACENCY_H
#define MANOTETE_GAME_UI_SCENE_ADJACENCY_H

#include <cstddef>
#include <string>
#include <vector>

#include "manotete/game/core/state.h"

namespace manotete::game::ui {
/** Whether a scene other than `scene_index` can still be linked to it. */
bool scene_has_candidates(const data::map &map_data, std::size_t scene_index);

/** Cheap signature of the only data the candidate list depends on. */
std::string scene_candidate_signature(const data::map &map_data,
                                      std::size_t scene_index);

/** Scenes that can still be linked to `scene_index`. */
std::vector<std::size_t> scene_candidate_indices(const data::map &map_data,
                                                 std::size_t scene_index);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_SCENE_ADJACENCY_H
