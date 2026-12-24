#include "manotete/game/data/scene.h"

#include <algorithm>
#include <cstddef>
#include <ranges>

namespace manotete::game::data {
void scene::add_adjacent(std::size_t other) {
    const int value = static_cast<int>(other);

    if (std::ranges::find(adjacent, value) != adjacent.end()) {
        return;
    }

    adjacent.push_back(value);
}

void scene::remove_adjacent(std::size_t other) {
    const int value = static_cast<int>(other);
    std::erase_if(adjacent, [value](int index) { return index == value; });
}

void scene::move_adjacent(std::size_t from, std::size_t to) {
    if (from >= adjacent.size() || to >= adjacent.size() || from == to) {
        return;
    }

    const int moved = adjacent.at(from);
    adjacent.erase(adjacent.begin() + static_cast<long>(from));
    adjacent.insert(adjacent.begin() + static_cast<long>(to), moved);
}

bool scene::is_adjacent(std::size_t other) const {
    const int value = static_cast<int>(other);
    return std::ranges::find(adjacent, value) != adjacent.end();
}
} // namespace manotete::game::data
