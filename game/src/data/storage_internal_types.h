#ifndef MANOTETE_GAME_DATA_STORAGE_INTERNAL_TYPES_H
#define MANOTETE_GAME_DATA_STORAGE_INTERNAL_TYPES_H

#include <cstddef>

namespace manotete::game::data {
/// One stored adjacency edge. It waits because a scene may name an adjacency to
/// a scene that has not been parsed yet; the pairs apply once every scene
/// exists.
struct adjacency_edge {
    std::size_t scene_index;
    int other_index;
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_STORAGE_INTERNAL_TYPES_H
