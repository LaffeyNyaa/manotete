#ifndef MANOTETE_APPS_COMMAND_LINE_H
#define MANOTETE_APPS_COMMAND_LINE_H

#include <cstdint>
#include <string>

namespace manotete::apps {
/// What a launch does before any window exists.
enum class launch_mode : std::uint8_t { Windowed = 0, Import, Map };

/// The parsed launch request; `argument` holds the package path of `Import`
/// and the map query of `Map`.
struct command_line {
    launch_mode mode = launch_mode::Windowed;
    std::string argument;
    bool clear_shader_cache = false;
};
} // namespace manotete::apps

#endif // MANOTETE_APPS_COMMAND_LINE_H
