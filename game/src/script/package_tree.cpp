#include "manotete/game/script/package_tree.h"

#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/platform/file.h"

namespace manotete::game::script::detail {
void package_tree::collect_files(const tree_walk &walk,
                                 std::vector<std::string> &out) {
    for (const std::string &entry : engine::platform::file::file_io::entries(
             walk.directory, "*", engine::platform::file::entry_filter::All)) {
        const std::string child = engine::platform::file::join(
            {.directory = walk.directory, .name = entry});

        std::string relative = walk.base;

        if (!relative.empty()) {
            relative += '/';
        }

        relative += entry;

        if (engine::platform::file::file_io::is_directory(child)) {
            collect_files({.directory = child, .base = relative}, out);
        } else {
            out.push_back(std::move(relative));
        }
    }
}
} // namespace manotete::game::script::detail
