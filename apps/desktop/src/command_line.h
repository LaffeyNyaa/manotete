#pragma once

#include <optional>
#include <string>

namespace mano::apps {

/** What a launch does before any window exists. */
enum class launch_mode { Windowed = 0, Import, Map };

/** The parsed launch request; `argument` holds the package path of `Import`
    and the map query of `Map`. */
struct command_line {
    launch_mode mode = launch_mode::Windowed;
    std::string argument;
    bool clear_shader_cache = false;
};

/** Reads the supported arguments; an unknown argument, a missing value or two
    choosers together are reported to the log as a localized error and yield
    nothing, which the caller turns into a failed exit instead of a startup. */
std::optional<command_line> parse_command_line(int argc, char *argv[]);

} // namespace mano::apps
