#ifndef MANOTETE_GAME_SCRIPT_PACKAGE_INTERNAL_TYPES_H
#define MANOTETE_GAME_SCRIPT_PACKAGE_INTERNAL_TYPES_H

#include <string>

namespace manotete::game::script {
/// The folder a package is packed from and the relative prefix its entries
/// carry, bundled so a swapped pair cannot compile.
struct tree_walk {
    std::string directory;
    std::string base;
};
} // namespace manotete::game::script

#endif // MANOTETE_GAME_SCRIPT_PACKAGE_INTERNAL_TYPES_H
