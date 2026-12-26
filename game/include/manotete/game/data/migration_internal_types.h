#ifndef MANOTETE_GAME_DATA_MIGRATION_INTERNAL_TYPES_H
#define MANOTETE_GAME_DATA_MIGRATION_INTERNAL_TYPES_H

#include <string>
#include <vector>

#include "manotete/game/data/entity_paths.h"

namespace manotete::game::data {
/// The names one entity kind migrates to, together with the pairs whose id
/// actually moves, so a later document only follows the references it must.
struct rename_plan {
    std::vector<std::string> desired;
    std::vector<id_pair> changed;
};
} // namespace manotete::game::data

#endif // MANOTETE_GAME_DATA_MIGRATION_INTERNAL_TYPES_H
