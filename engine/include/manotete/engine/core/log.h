#ifndef MANOTETE_ENGINE_CORE_LOG_H
#define MANOTETE_ENGINE_CORE_LOG_H

#include <cstdint>
#include <exception>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::core {
enum class log_level : std::uint8_t {
    Info = 0,
    Warning,
    Error,
};

/// Owns the console and rotating file sinks for engine records.
class log {
  public:
    /// @return The bracketed tag for `level` in console and log-file records.
    static std::string_view level_name(log_level level);

    /// Composes `[YYYY-MM-DD HH:MM:SS.mmm] [TAG] text` records out of a level
    /// and its text; text spanning several lines yields one record per line.
    /// @throws std::bad_alloc or std::format_error on allocation or formatting
    /// failure.
    static std::vector<std::string> format_lines(log_level level,
                                                 std::string_view text);

    /// Writes `text` to the console and the current log file, tagging every
    /// line with its timestamp and level.
    /// @throws std::bad_alloc when a container or string grows.
    static void write(log_level level, std::string_view text);

    /// Flushes and closes the log file; later writes stay console-only.
    static void close();

    /// Writes the localized text of `key` at `level`, with no arguments to
    /// format.
    /// @throws std::bad_alloc when the localized text cannot be allocated.
    static void message(log_level level, std::string_view key);

    /// Writes the localized text of `key` at `level`. Each argument must be
    /// format-compatible with that text.
    /// @throws std::bad_alloc or std::format_error on allocation or formatting
    /// failure.
    template <typename... arg_types>
    static void message(log_level level, std::string_view key,
                        const arg_types &...args) {
        const std::string text(i18n::tr(key));

        try {
            write(level, std::vformat(text, std::make_format_args(args...)));
        } catch (const std::exception &) {
            write(level, text);
        }
    }

    template <typename... arg_types>
    static void info(std::string_view key, const arg_types &...args) {
        message(log_level::Info, key, args...);
    }

    template <typename... arg_types>
    static void warning(std::string_view key, const arg_types &...args) {
        message(log_level::Warning, key, args...);
    }

    template <typename... arg_types>
    static void error(std::string_view key, const arg_types &...args) {
        message(log_level::Error, key, args...);
    }

    /// Callable alias for the level-specific message dispatchers, kept so
    /// callers can spell `log_info(...)` without a free function.
    struct info_fn {
        template <typename... arg_types>
        void operator()(std::string_view key, const arg_types &...args) const {
            info(key, args...);
        }
    };

    struct warning_fn {
        template <typename... arg_types>
        void operator()(std::string_view key, const arg_types &...args) const {
            warning(key, args...);
        }
    };

    struct error_fn {
        template <typename... arg_types>
        void operator()(std::string_view key, const arg_types &...args) const {
            error(key, args...);
        }
    };

    struct message_fn {
        template <typename... arg_types>
        void operator()(log_level level, std::string_view key,
                        const arg_types &...args) const {
            message(level, key, args...);
        }
    };
};

inline constexpr log::message_fn log_message{};
inline constexpr log::info_fn log_info{};
inline constexpr log::warning_fn log_warning{};
inline constexpr log::error_fn log_error{};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_LOG_H
