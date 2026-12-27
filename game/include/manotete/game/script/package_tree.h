#ifndef MANOTETE_GAME_SCRIPT_PACKAGE_TREE_H
#define MANOTETE_GAME_SCRIPT_PACKAGE_TREE_H

#include <string>
#include <vector>

namespace manotete::game::script {
/// Lists every file below one source folder as a relative path, so a package
/// carries the script's whole folder tree instead of the files a manifest
/// happened to name.
struct package_tree {
    /// The folder a package is packed from and the relative prefix its entries
    /// carry, bundled so a swapped pair cannot compile.
    struct tree_walk {
        std::string directory;
        std::string base;
    };

    /// Walks one folder depth first, appending each file's '/'-separated path
    /// relative to `walk.base`.
    /// @param walk Folder to walk and the relative prefix to prepend.
    /// @param out Caller-owned list the relative paths are appended to.
    /// @throws std::bad_alloc when a path or the list grows.
    static void collect_files(const tree_walk &walk,
                              std::vector<std::string> &out);
};
} // namespace manotete::game::script

#endif // MANOTETE_GAME_SCRIPT_PACKAGE_TREE_H
