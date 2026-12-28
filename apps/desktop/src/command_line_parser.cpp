#include "manotete/apps/command_line_parser.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"

namespace manotete::apps {
struct command_line_parser::impl {
    struct mode_option {
        std::string_view flag;
        std::string_view value;
    };

    command_line parsed;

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

    static void report_unknown(std::string_view argument) {
        manotete::engine::core::log_error(
            manotete::engine::i18n::key::cliUnknownArgument, argument);

        manotete::engine::core::log_error(
            manotete::engine::i18n::key::cliSupportedArguments);
    }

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
