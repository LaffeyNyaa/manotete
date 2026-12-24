#include "manotete/apps/command_line_parser.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::apps {
namespace {
/// The flag and its value of one headless mode; bundled so a call can never
/// swap the two adjacent texts.
struct mode_option {
    std::string_view flag;
    std::string_view value;
};
} // namespace

struct command_line_parser::impl {
    command_line parsed;

    /// Reports the missing value here so the caller can refuse the whole
    /// launch.
    /// @param argv Full argument vector including the program name.
    /// @param index Index of the option expecting a value.
    /// @return The following value, or nullopt after logging the refusal.
    /// @throws std::bad_alloc when logging allocates.
    [[nodiscard]] static std::optional<std::string_view>
    option_value(std::span<char *> argv, std::size_t index) {
        if (index + 1 < argv.size()) {
            const char *next = argv.subspan(index + 1, 1).front();

            if (next != nullptr) {
                const std::string_view value(next);

                if (!value.empty() && !value.starts_with("--")) {
                    return value;
                }
            }
        }

        manotete::engine::core::log_error(
            manotete::engine::i18n::key::cliMissingValue,
            argv.subspan(index, 1).front());

        return std::nullopt;
    }

    /// A mistyped run also names the arguments that would have worked.
    /// @param argument The argument that was refused.
    /// @throws std::bad_alloc when logging allocates.
    static void report_unknown(std::string_view argument) {
        manotete::engine::core::log_error(
            manotete::engine::i18n::key::cliUnknownArgument, argument);

        manotete::engine::core::log_error(
            manotete::engine::i18n::key::cliSupportedArguments);
    }

    /// One launch never mixes the two headless runs.
    /// @param mode Mode selected by the current option.
    /// @param option Flag and value to install, bundled against swapping.
    /// @return False after logging a conflicting second mode.
    /// @throws std::bad_alloc when storing the value or logging allocates.
    bool choose_mode(launch_mode mode, const mode_option &option) {
        if (parsed.mode != launch_mode::Windowed) {
            manotete::engine::core::log_error(
                manotete::engine::i18n::key::cliConflictArgument, option.flag);

            return false;
        }

        parsed.mode = mode;
        parsed.argument.assign(option.value);
        return true;
    }

    /// @param argv Full argument vector including the program name.
    /// @return The parsed launch request, or nullopt when refused.
    /// @throws std::bad_alloc when storing an option value or logging
    ///         allocates.
    [[nodiscard]] std::optional<command_line> parse(std::span<char *> argv) {
        parsed = command_line{};

        for (std::size_t index = 1; index < argv.size(); ++index) {
            const char *argument = argv.subspan(index, 1).front();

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
                    option_value(argv, index);

                if (!value) {
                    return std::nullopt;
                }

                const launch_mode mode =
                    text == "--import" ? launch_mode::Import : launch_mode::Map;

                if (!choose_mode(mode, {.flag = text, .value = *value})) {
                    return std::nullopt;
                }

                ++index;
                continue;
            }

            report_unknown(text);
            return std::nullopt;
        }

        return parsed;
    }
};

command_line_parser::command_line_parser() : impl_(std::make_unique<impl>()) {}

command_line_parser::~command_line_parser() = default;

std::optional<command_line> command_line_parser::parse(std::span<char *> argv) {
    return impl_->parse(argv);
}
} // namespace manotete::apps
