#include "manotete/game/data/map.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

namespace manotete::game::data {
int map::scene_add(const std::string &scene_name,
                   const scene_placement &placement) {
    scene scene_data;
    scene_data.name = scene_name;
    scene_data.position = placement.position;
    scene_data.yaw = placement.yaw;
    scenes.push_back(std::move(scene_data));
    return static_cast<int>(scenes.size() - 1);
}

void map::scene_remove(std::size_t index) {
    if (index >= scenes.size()) {
        return;
    }

    scenes.erase(scenes.begin() + static_cast<long>(index));

    for (scene &scene_data : scenes) {
        std::vector<int> kept;
        kept.reserve(scene_data.adjacent.size());

        for (int other : scene_data.adjacent) {
            if (std::cmp_equal(other, index)) {
                continue;
            }

            kept.push_back(std::cmp_greater(other, index) ? other - 1 : other);
        }

        scene_data.adjacent = std::move(kept);
    }

    if (spawn_scene.has_value() && std::cmp_equal(*spawn_scene, index)) {
        spawn_scene =
            scenes.empty() ? std::optional<int>{} : std::optional<int>{0};
    } else if (spawn_scene.has_value() &&
               std::cmp_greater(*spawn_scene, index)) {
        --*spawn_scene;
    }

    if (spawn_scene.has_value() &&
        static_cast<std::size_t>(*spawn_scene) >= scenes.size()) {
        spawn_scene =
            scenes.empty()
                ? std::optional<int>{}
                : std::optional<int>{static_cast<int>(scenes.size()) - 1};
    }
}

std::vector<float> map::floors() const {
    std::vector<int> levels;
    levels.reserve(scenes.size());

    std::ranges::transform(
        scenes, std::back_inserter(levels), [](const scene &scene_data) {
            return static_cast<int>(
                std::lround(scene_data.position.at(1) / floor_height));
        });

    std::ranges::sort(levels);
    levels.erase(std::ranges::unique(levels).begin(), levels.end());

    std::vector<float> floors;
    floors.reserve(levels.size());

    std::ranges::transform(levels, std::back_inserter(floors), [](int level) {
        return static_cast<float>(level) * floor_height;
    });

    return floors;
}

int map::music_add(const music_track &track) {
    musics.push_back(track);
    return static_cast<int>(musics.size() - 1);
}

void map::music_remove(std::size_t index) {
    if (index >= musics.size()) {
        return;
    }

    musics.erase(musics.begin() + static_cast<long>(index));
}

std::optional<std::size_t> map::music_index(const std::string &track_id) const {
    const auto found = std::ranges::find(musics, track_id, &music_track::id);

    if (found == musics.end()) {
        return {};
    }

    return static_cast<std::size_t>(found - musics.begin());
}

bool map::scene_is_adjacent(std::size_t scene_index,
                            std::size_t other_index) const {
    if (scene_index >= scenes.size()) {
        return false;
    }

    return scenes.at(scene_index).is_adjacent(other_index);
}

void map::scene_add_adjacent(std::size_t scene_index, std::size_t other_index) {
    if (scene_index >= scenes.size() || other_index >= scenes.size() ||
        scene_index == other_index) {
        return;
    }

    if (scene_is_adjacent(scene_index, other_index)) {
        return;
    }

    scenes.at(scene_index).add_adjacent(other_index);
    scenes.at(other_index).add_adjacent(scene_index);
}

void map::scene_remove_adjacent(std::size_t scene_index,
                                std::size_t other_index) {
    if (scene_index >= scenes.size()) {
        return;
    }

    scenes.at(scene_index).remove_adjacent(other_index);

    if (other_index < scenes.size()) {
        scenes.at(other_index).remove_adjacent(scene_index);
    }
}

void map::scene_move_adjacent(std::size_t scene_index, std::size_t from,
                              std::size_t to) {
    if (scene_index >= scenes.size()) {
        return;
    }

    scenes.at(scene_index).move_adjacent(from, to);
}
} // namespace manotete::game::data
