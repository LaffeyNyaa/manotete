#include "manotete/engine/video/temp_name_counter.h"

#include <chrono>
#include <string>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"

namespace manotete::engine::video::video_detail {
temp_name_counter &temp_name_counter::instance() {
    static temp_name_counter counter;
    return counter;
}

unsigned temp_name_counter::next() { return counter_.fetch_add(1); }

std::string temp_name_counter::make_temp_path() {
    const std::string directory = platform::paths::pref_directory();

    if (directory.empty()) {
        return {};
    }

    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();

    const std::string name = "video-" + std::to_string(stamp) + "-" +
                             std::to_string(next()) + ".mp4";

    return platform::file::join({.directory = directory, .name = name});
}
} // namespace manotete::engine::video::video_detail
