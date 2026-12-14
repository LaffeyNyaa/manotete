#ifndef MANOTETE_APPS_COMMAND_LINE_H
#define MANOTETE_APPS_COMMAND_LINE_H

#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace manotete::apps {
/** What a launch does before any window exists. */
enum class launch_mode : std::uint8_t { Windowed = 0, Import, Map };

/** The parsed launch request; `argument` holds the package path of `Import`
    and the map query of `Map`. */
struct command_line {
    launch_mode mode = launch_mode::Windowed;
    std::string argument;
    bool clear_shader_cache = false;
};

/** Reports why a command line was refused and returns nothing, so a mistyped
    launch exits instead of opening a window. */
std::optional<command_line> parse_command_line(std::span<char *> argv);
} // namespace manotete::apps

#endif // MANOTETE_APPS_COMMAND_LINE_H
