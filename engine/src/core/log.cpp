#include "manotete/engine/core/log.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <format>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/env.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"

#include "locales_embedded.h"

namespace manotete::engine::core {
namespace {
constexpr std::size_t max_log_files = 8;

/// How long a non-error record may wait in the stream buffer before the file
/// is forced to disk; errors always flush at once.
constexpr std::uint64_t flush_interval_ms = 1000;

/// The folder the log files live in, under the user data directory. A view
/// because it is only ever joined onto that directory.
constexpr std::string_view log_subdirectory = "logs";

/// Environment variable that relocates the whole log folder. The test suite
/// sets it so running the tests never writes to, or prunes, the player's own
/// logs; a shipped game never sets it, so its logs stay where they were.
constexpr std::string_view log_directory_env = "MANOTETE_LOG_DIR";

struct calendar {
    int year = 1970;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int millisecond = 0;
};

/// Routes the messages other SDL users log into the same console and file, so
/// nothing the engine libraries report can silently disappear.
/// @throws std::bad_alloc when a container or string grows.
void SDLCALL sdl_log_output(void *userdata, int category,
                            SDL_LogPriority priority, const char *message) {
    (void)userdata;

    if (message == nullptr) {
        return;
    }

    try {
        log_level level = log_level::Info;

        if (priority == SDL_LOG_PRIORITY_WARN) {
            level = log_level::Warning;
        } else if (priority == SDL_LOG_PRIORITY_ERROR ||
                   priority == SDL_LOG_PRIORITY_CRITICAL) {
            level = log_level::Error;
        }

        const std::string tagged =
            std::format("[SDL:{}] {}", category, message);

        log::write(level, tagged);
    } catch (...) {
        // A record must never escape through the logger, and the logger
        // cannot report its own failure.
        [[maybe_unused]] const std::exception_ptr ignored =
            std::current_exception();
    }
}

struct log_state {
    static log_state &instance() {
        static log_state instance;
        return instance;
    }

    static calendar now_calendar() {
        const auto instant = std::chrono::system_clock::now();

        const std::time_t seconds =
            std::chrono::system_clock::to_time_t(instant);

        const long long epoch_milliseconds =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                instant.time_since_epoch())
                .count();

        std::tm broken{};

#ifdef _WIN32
        if (localtime_s(&broken, &seconds) != 0) {
            (void)gmtime_s(&broken, &seconds);
        }
#else
        if (localtime_r(&seconds, &broken) == nullptr) {
            gmtime_r(&seconds, &broken);
        }
#endif

        calendar result;
        result.year = broken.tm_year + 1900;
        result.month = broken.tm_mon + 1;
        result.day = broken.tm_mday;
        result.hour = broken.tm_hour;
        result.minute = broken.tm_min;
        result.second = broken.tm_sec;
        result.millisecond = static_cast<int>(epoch_milliseconds % 1000);
        return result;
    }

    static std::string log_head(log_level level, const calendar &stamp) {
        return std::format("[{:04}-{:02}-{:02} {:02}:{:02}:{:02}.{:03}] [{}] ",
                           stamp.year, stamp.month, stamp.day, stamp.hour,
                           stamp.minute, stamp.second, stamp.millisecond,
                           log::level_name(level));
    }

    static std::string log_directory() {
        const std::optional<std::string> relocated =
            platform::env::read_env(log_directory_env);

        if (relocated.has_value() && !relocated->empty()) {
            return *relocated;
        }

        const std::string base = platform::paths::pref_directory();

        if (base.empty()) {
            return {};
        }

        return platform::file::join(
            {.directory = base, .name = log_subdirectory});
    }

    static std::string log_file_name(const calendar &stamp) {
        // The token keeps two windows launched in the same second apart: both
        // would otherwise append to one file and interleave their lines. The
        // timestamp stays the fixed-width prefix, so the newest-first name sort
        // that keeps the most recent files is unaffected.
        return std::format("{:04}{:02}{:02}-{:02}{:02}{:02}-{:03}-{}.log",
                           stamp.year, stamp.month, stamp.day, stamp.hour,
                           stamp.minute, stamp.second, stamp.millisecond,
                           platform::file::file_io::random_token(6));
    }

    /// Removes every log file older than the newest `max_log_files` of them.
    /// @throws std::bad_alloc when a container or string grows.
    static void prune_logs(const std::string &directory,
                           const std::string &current) {
        int count = 0;

        const auto release = [](char **list) {
            SDL_free(static_cast<void *>(list));
        };

        std::unique_ptr<char *, decltype(release)> found(
            SDL_GlobDirectory(directory.c_str(), "*.log", 0, &count), release);

        if (found == nullptr) {
            return;
        }

        std::vector<std::string> names;
        names.reserve(static_cast<std::size_t>(count));

        const auto present = [](const char *name) { return name != nullptr; };

        std::ranges::transform(
            std::views::counted(found.get(),
                                static_cast<std::ptrdiff_t>(count)) |
                std::views::filter(present),
            std::back_inserter(names),
            [](const char *name) { return std::string(name); });

        if (names.size() <= max_log_files) {
            return;
        }

        std::ranges::sort(
            names, [](const std::string &left, const std::string &right) {
                return left > right;
            });

        std::ranges::for_each(
            names | std::views::drop(max_log_files),
            [&directory, &current](const std::string &name) {
                if (name == current) {
                    return;
                }

                platform::file::file_io::remove_quiet(platform::file::join(
                    {.directory = directory, .name = name}));
            });
    }

    /// Writes one composed line straight to the console. The game's own lines
    /// never pass through SDL's logger, so the console shows them exactly as
    /// the log file does, without a duplicated priority prefix.
    static void console_write(log_level level, const std::string &line) {
        std::FILE *out = level == log_level::Info ? stdout : stderr;

        (void)std::fputs(line.c_str(), out);
        (void)std::fputs("\n", out);
        (void)std::fflush(out);
    }

    static void print_console(log_level level,
                              const std::vector<std::string> &lines) {
        std::ranges::for_each(lines, [level](const std::string &line) {
            console_write(level, line);
        });
    }

    /// Copies every line of one record into the buffered stream; the flush
    /// policy lives in the caller so ordinary frames pay no syscall.
    /// @throws std::bad_alloc when a container or string grows.
    static void append_lines(SDL_IOStream *stream,
                             const std::vector<std::string> &lines) {
        for (const std::string &line : lines) {
            SDL_WriteIO(stream, line.data(), line.size());
            SDL_WriteIO(stream, "\n", 1);
        }
    }

    void write(log_level level, std::string_view text) {
        try {
            const std::scoped_lock lock(mutex);

            if (!routed) {
                routed = true;
                SDL_SetLogOutputFunction(sdl_log_output, nullptr);
            }

            const std::vector<std::string> lines =
                log::format_lines(level, text);

            print_console(level, lines);

            if (!attempted) {
                attempted = true;
                open = open_file(now_calendar());

                if (!open) {
                    warn_open_failure();
                }
            }

            if (open && stream != nullptr) {
                append_lines(stream, lines);
                maybe_flush(level);
            }
        } catch (...) {
            // A record must never escape through the logger, and the logger
            // cannot report its own failure, so the file sink is abandoned and
            // every later line stays console-only.
            open = false;
        }
    }

    void close() {
        try {
            const std::scoped_lock lock(mutex);
            closed = true;

            if (stream != nullptr) {
                SDL_FlushIO(stream);
                SDL_CloseIO(stream);
                stream = nullptr;
            }

            open = false;
        } catch (...) {
            // The lock itself is the only thing here that can throw, so the
            // stream stays open; marking the log closed still stops every
            // later write from reaching it.
            closed = true;
            open = false;
        }
    }

    /// An ERROR must survive an abrupt stop, so it flushes at once; the steady
    /// stream of informational records instead flushes once per interval so a
    /// busy frame pays no syscall.
    void maybe_flush(log_level level) {
        const std::uint64_t now = SDL_GetTicks();
        const bool urgent = level == log_level::Error;

        if (!urgent && now - last_flush < flush_interval_ms) {
            return;
        }

        last_flush = now;
        SDL_FlushIO(stream);
    }

    bool open_file(const calendar &stamp) {
        if (closed) {
            return false;
        }

        const std::string directory = log_directory();

        if (directory.empty() ||
            !platform::file::file_io::make_dir(directory)) {
            return false;
        }

        const std::string name = log_file_name(stamp);

        const std::string path =
            platform::file::join({.directory = directory, .name = name});

        stream = SDL_IOFromFile(path.c_str(), "a");

        if (stream == nullptr) {
            return false;
        }

        prune_logs(directory, name);
        return true;
    }

    /// Reports a failed open once, on the console only.
    void warn_open_failure() {
        if (warned) {
            return;
        }

        warned = true;

        const std::string text =
            i18n::format(i18n::key::logFileUnavailable, SDL_GetError());

        print_console(log_level::Warning,
                      log::format_lines(log_level::Warning, text));
    }

    /// Recursive because a failed log-directory creation is itself logged, so
    /// that record re-enters `write` on the same thread while the first one
    /// still holds the lock.
    std::recursive_mutex mutex;

    SDL_IOStream *stream = nullptr;
    std::uint64_t last_flush = 0;
    bool attempted = false;
    bool open = false;
    bool closed = false;
    bool warned = false;
    bool routed = false;
};
} // namespace

std::string_view log::level_name(log_level level) {
    switch (level) {
    case log_level::Info:
        return "INFO";
    case log_level::Warning:
        return "WARN";
    case log_level::Error:
        return "ERROR";
    }

    return "INFO";
}

std::vector<std::string> log::format_lines(log_level level,
                                           std::string_view text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.remove_suffix(1);
    }

    const std::string head =
        log_state::log_head(level, log_state::now_calendar());

    std::vector<std::string> lines;

    for (std::size_t start = 0;;) {
        const std::size_t break_at = text.find('\n', start);

        const std::size_t stop =
            break_at == std::string_view::npos ? text.size() : break_at;

        std::string line(text.substr(start, stop - start));

        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        lines.push_back(head + line);

        if (break_at == std::string_view::npos) {
            break;
        }

        start = break_at + 1;
    }

    return lines;
}

void log::write(log_level level, std::string_view text) {
    log_state::instance().write(level, text);
}

void log::message(log_level level, std::string_view key) {
    const std::string text(i18n::tr(key));
    write(level, text);
}

void log::close() { log_state::instance().close(); }
} // namespace manotete::engine::core
