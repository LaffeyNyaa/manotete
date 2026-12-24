#ifndef MANOTETE_GAME_DATA_MAP_H
#define MANOTETE_GAME_DATA_MAP_H

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "manotete/game/data/model_common.h"
#include "manotete/game/data/scene.h"

namespace manotete::game::data {
struct map {
    std::string id;
    std::string name;
    std::string thumbnail;

    /// The scene a player enters at; empty when the map has no scene.
    std::optional<int> spawn_scene = 0;

    /// The world's standing setup the editor edits as free text; the bots'
    /// system prompts embed it like a persona.
    std::string background;

    std::vector<scene> scenes;
    std::vector<music_track> musics;

    int scene_add(const std::string &name, const scene_placement &placement);

    /// Removes a scene of the bare map only; `store::map_scene_remove` also
    /// keeps the scripts that bind their scenes to it in step.
    void scene_remove(std::size_t index);

    /// Links two scenes in both directions; ignored when already linked.
    void scene_add_adjacent(std::size_t scene_index, std::size_t other_index);

    /// Unlinks two scenes in both directions.
    void scene_remove_adjacent(std::size_t scene_index,
                               std::size_t other_index);

    void scene_move_adjacent(std::size_t scene_index, std::size_t from,
                             std::size_t to);

    [[nodiscard]] bool scene_is_adjacent(std::size_t scene_index,
                                         std::size_t other_index) const;

    /// Collects the distinct storeys, snapped to whole storeys.
    [[nodiscard]] std::vector<float> floors() const;

    /// Adds a track and returns its index; the caller assigns id/rel/name/gain.
    int music_add(const music_track &track);

    void music_remove(std::size_t index);

    /// Returns the index of a track id; empty when absent.
    [[nodiscard]] std::optional<std::size_t>
    music_index(const std::string &id) const;
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_MAP_H
