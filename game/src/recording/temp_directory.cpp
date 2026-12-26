#include "manotete/game/recording/temp_directory.h"

#include <utility>

#include "manotete/engine/platform/file.h"

namespace manotete::game::recording::detail {
temp_directory::temp_directory(std::string path) : dir_path_(std::move(path)) {}

temp_directory::~temp_directory() {
    if (!dir_path_.empty()) {
        engine::platform::file::file_io::remove_tree_quiet(dir_path_);
    }
}

void temp_directory::release() { dir_path_.clear(); }
} // namespace manotete::game::recording::detail
