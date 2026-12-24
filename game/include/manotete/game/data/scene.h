#ifndef MANOTETE_GAME_DATA_SCENE_H
#define MANOTETE_GAME_DATA_SCENE_H

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "manotete/game/data/model_common.h"

namespace manotete::game::data {
struct scene {
    std::string name;
    std::string image;
    std::array<float, 3> position{};
    float yaw = 0.0F;

    /// Whether voices spoken inside this scene carry a short indoor echo.
    bool indoor_echo = false;

    std::vector<int> adjacent;
    std::string music_id;

    void add_adjacent(std::size_t other);
    void remove_adjacent(std::size_t other);
    void move_adjacent(std::size_t from, std::size_t to);
    [[nodiscard]] bool is_adjacent(std::size_t other) const;
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_SCENE_H
