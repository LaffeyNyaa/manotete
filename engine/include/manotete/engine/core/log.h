#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"

namespace manotete::engine::core {
enum class log_level : std::uint8_t {
    Info = 0,
    Warning,
    Error,
};

/** The bracketed tag a level gets in the console and in the log file. */
const char *log_level_name(log_level level);

/** Composes `[YYYY-MM-DD HH:MM:SS.mmm] [TAG] text` records out of a level and
    its text; text spanning several lines yields one record per line. */
std::vector<std::string> log_format_lines(log_level level,
                                          std::string_view text);

/** Writes `text` to the console and the current log file, tagging every line
    with its timestamp and level. */
void log_write(log_level level, const char *text);

/** Flushes and closes the log file; later writes stay console-only. */
void log_close();

/** Writes the localized text of `key` at `level`, with no arguments to
    format. */
void log_message(log_level level, std::string_view key);

/** Writes the localized text of `key` at `level`. Each argument must be
    printf-compatible with that text; sizes go to `unsigned long long`. */
template <typename... Args>
void log_message(log_level level, std::string_view key, const Args &...args) {
    const std::string text(i18n::tr(key));
    std::array<char, 2048> buffer;

    SDL_snprintf(buffer.data(), sizeof(buffer), text.c_str(), args...);
    log_write(level, buffer.data());
}

template <typename... Args>
void log_info(std::string_view key, const Args &...args) {
    log_message(log_level::Info, key, args...);
}

template <typename... Args>
void log_warning(std::string_view key, const Args &...args) {
    log_message(log_level::Warning, key, args...);
}

template <typename... Args>
void log_error(std::string_view key, const Args &...args) {
    log_message(log_level::Error, key, args...);
}
} // namespace manotete::engine::core
