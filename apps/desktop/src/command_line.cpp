#include "command_line.h"

#include <optional>
#include <string_view>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"

namespace mano::apps {
namespace {

/** The value that follows the option at `index`; reports the localized error
    and returns nothing when the command line ends first, because a chooser
    without its value cannot start anything. */
std::optional<std::string_view> option_value(int argc, char *argv[],
                                             int index) {
    if (index + 1 < argc && argv[index + 1] != nullptr &&
        argv[index + 1][0] != '\0') {
        return std::string_view(argv[index + 1]);
    }

    mano::engine::core::log_error(mano::engine::i18n::key::cliMissingValue,
                                  argv[index]);

    return std::nullopt;
}

/** Reports an argument the launcher does not know together with the ones it
    accepts, so a mistyped run still says what would have worked. */
void report_unknown(const char *argument) {
    mano::engine::core::log_error(mano::engine::i18n::key::cliUnknownArgument,
                                  argument);

    mano::engine::core::log_error(
        mano::engine::i18n::key::cliSupportedArguments);
}

/** Stores a mode and its value; a second mode is refused because one launch
    never mixes the two headless runs. */
bool choose_mode(command_line &parsed, launch_mode mode, const char *option,
                 std::string_view value) {
    if (parsed.mode != launch_mode::Windowed) {
        mano::engine::core::log_error(
            mano::engine::i18n::key::cliConflictArgument, option);

        return false;
    }

    parsed.mode = mode;
    parsed.argument.assign(value);
    return true;
}

} // namespace

std::optional<command_line> parse_command_line(int argc, char *argv[]) {
    command_line parsed;

    for (int index = 1; index < argc; ++index) {
        const char *argument = argv[index];

        if (argument == nullptr) {
            continue;
        }

        const std::string_view text(argument);

        if (text == "--no-shader-cache") {
            parsed.clear_shader_cache = true;
            continue;
        }

        if (text == "--import" || text == "--map") {
            const std::optional<std::string_view> value =
                option_value(argc, argv, index);

            if (!value) {
                return std::nullopt;
            }

            const launch_mode mode =
                text == "--import" ? launch_mode::Import : launch_mode::Map;

            if (!choose_mode(parsed, mode, argument, *value)) {
                return std::nullopt;
            }

            ++index;
            continue;
        }

        report_unknown(argument);
        return std::nullopt;
    }

    return parsed;
}

} // namespace mano::apps
