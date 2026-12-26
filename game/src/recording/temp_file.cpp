#include "manotete/game/recording/temp_file.h"

#include <utility>

#include "manotete/engine/platform/file.h"

namespace manotete::game::recording::detail {
temp_file::temp_file(std::string path) : file_path_(std::move(path)) {}

temp_file::~temp_file() {
    if (!file_path_.empty()) {
        engine::platform::file::file_io::remove_quiet(file_path_);
    }
}

void temp_file::set(std::string path) { file_path_ = std::move(path); }

void temp_file::release() { file_path_.clear(); }

const std::string &temp_file::path() const { return file_path_; }
} // namespace manotete::game::recording::detail
