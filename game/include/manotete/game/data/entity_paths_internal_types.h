#ifndef MANOTETE_GAME_DATA_ENTITY_PATHS_INTERNAL_TYPES_H
#define MANOTETE_GAME_DATA_ENTITY_PATHS_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::game::data {
/// Where an entity lives: its category folder and the id under it; bundled so
/// a swapped pair cannot compile.
struct category_folder {
    std::string_view category;
    std::string_view id;
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_ENTITY_PATHS_INTERNAL_TYPES_H
