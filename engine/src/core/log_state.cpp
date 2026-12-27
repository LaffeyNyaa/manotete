#include "manotete/engine/core/log_state.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <exception>
#include <format>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <spdlog/common.h>
#include <spdlog/details/log_msg.h>
#include <spdlog/logger.h>
#include <spdlog/pattern_formatter.h>
#include <spdlog/sinks/callback_sink.h>
#include <spdlog/sinks/sink.h>
#include <spdlog/sinks/stdout_sinks.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/env.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"

#include "locales_embedded.h"

namespace manotete::engine::core {
namespace {
constexpr std::size_t max_log_files = 8;

// 16 MB per file keeps a whole troubleshooting session in a handful of files
// while bounding the folder at 8 files x 16 MB = 128 MB, small enough to stay
// on any disk a game ships onto.
constexpr std::uint64_t max_log_file_bytes = std::uint64_t{16} * 1024 * 1024;

/// Consecutive `SDL_WriteIO` failures before the file sink is abandoned; one
/// failure can be a transient short write, a run means the device is gone.
constexpr int max_consecutive_write_failures = 3;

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
} // namespace

struct log_state::impl {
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

    static std::string log_file_name(const log_state::calendar &stamp) {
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

    static spdlog::level::level_enum spdlog_level(log_level level) {
        switch (level) {
        case log_level::Info:
            return spdlog::level::info;
        case log_level::Warning:
            return spdlog::level::warn;
        case log_level::Error:
            return spdlog::level::err;
        }

        return spdlog::level::info;
    }

    /// Builds a line logger that emits the composed record unchanged, so the
    /// console and the log file carry the same bytes the formatter produced.
    static std::shared_ptr<spdlog::logger>
    make_logger(std::string name, std::shared_ptr<spdlog::sinks::sink> sink) {
        auto logger =
            std::make_shared<spdlog::logger>(std::move(name), std::move(sink));

        logger->set_level(spdlog::level::trace);

        logger->set_formatter(std::make_unique<spdlog::pattern_formatter>(
            "%v", spdlog::pattern_time_type::local, "\n"));

        logger->set_error_handler([](const std::string &message) {
            throw std::runtime_error(message);
        });

        return logger;
    }

    spdlog::logger &console_logger(log_level level) {
        if (!console_info) {
            console_info =
                make_logger("manotete-console-info",
                            std::make_shared<spdlog::sinks::stdout_sink_mt>());

            console_error =
                make_logger("manotete-console-error",
                            std::make_shared<spdlog::sinks::stderr_sink_mt>());
        }

        return level == log_level::Info ? *console_info : *console_error;
    }

    /// Writes one composed record straight to the console. The game's own
    /// lines never pass through SDL's logger, so the console shows them exactly
    /// as the log file does, without a duplicated priority prefix.
    void print_console(log_level level, const std::vector<std::string> &lines) {
        spdlog::logger &logger = console_logger(level);
        const spdlog::level::level_enum spdlog_lvl = spdlog_level(level);

        for (const std::string &line : lines) {
            logger.log(spdlog_lvl, line);
            logger.flush();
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
                open = open_file(log_state::now_calendar());

                if (!open) {
                    warn_open_failure();
                }
            }

            if (open && file_logger) {
                const spdlog::level::level_enum spdlog_lvl =
                    spdlog_level(level);

                for (const std::string &line : lines) {
                    file_logger->log(spdlog_lvl, line);
                }

                maybe_flush(level);
            }
        } catch (...) {
            // A record must never escape through the logger, and the logger
            // cannot report its own failure, so the file sink is abandoned and
            // every later line stays console-only.
            open = false;
            file_logger.reset();

            if (stream != nullptr) {
                SDL_CloseIO(stream);
                stream = nullptr;
            }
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

            file_logger.reset();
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
        if (stream == nullptr) {
            return;
        }

        const std::uint64_t now = SDL_GetTicks();
        const bool urgent = level == log_level::Error;

        if (!urgent && now - last_flush < flush_interval_ms) {
            return;
        }

        last_flush = now;
        SDL_FlushIO(stream);
    }

    bool open_file(const log_state::calendar &stamp) {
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

        log_directory_path = directory;
        written_bytes = 0;
        consecutive_write_failures = 0;

        prune_logs(directory, name);

        try {
            auto sink = std::make_shared<spdlog::sinks::callback_sink_mt>(
                [this](const spdlog::details::log_msg &message) {
                    write_record(message.payload);
                });

            file_logger = make_logger("manotete-file", std::move(sink));
        } catch (...) {
            SDL_CloseIO(stream);
            stream = nullptr;
            throw;
        }

        return true;
    }

    /// Writes one composed record and its newline, rotating the file once it
    /// reaches the size cap and abandoning the sink after repeated write
    /// failures so a full disk falls back to the console instead of losing
    /// every later record too.
    void write_record(std::string_view payload) {
        if (!open || stream == nullptr) {
            return;
        }

        const std::size_t written =
            SDL_WriteIO(stream, payload.data(), payload.size());

        const std::size_t newline =
            written == payload.size() ? SDL_WriteIO(stream, "\n", 1) : 0;

        if (written != payload.size() || newline != 1) {
            ++consecutive_write_failures;

            if (consecutive_write_failures >= max_consecutive_write_failures) {
                SDL_CloseIO(stream);
                stream = nullptr;
                open = false;
                warn_open_failure();
            }

            return;
        }

        consecutive_write_failures = 0;
        written_bytes += static_cast<std::uint64_t>(written + newline);

        if (written_bytes >= max_log_file_bytes) {
            rotate_file();
        }
    }

    /// Closes the full file and opens its successor under a fresh name, then
    /// re-runs the prune so the oldest file drops as the new one joins.
    void rotate_file() {
        if (stream != nullptr) {
            SDL_FlushIO(stream);
            SDL_CloseIO(stream);
            stream = nullptr;
        }

        if (log_directory_path.empty() || closed) {
            open = false;
            return;
        }

        const std::string name = log_file_name(log_state::now_calendar());

        const std::string path = platform::file::join(
            {.directory = log_directory_path, .name = name});

        stream = SDL_IOFromFile(path.c_str(), "a");

        if (stream == nullptr) {
            open = false;
            return;
        }

        written_bytes = 0;
        consecutive_write_failures = 0;

        prune_logs(log_directory_path, name);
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

    std::shared_ptr<spdlog::logger> console_info;
    std::shared_ptr<spdlog::logger> console_error;
    std::shared_ptr<spdlog::logger> file_logger;
    SDL_IOStream *stream = nullptr;
    std::string log_directory_path;
    std::uint64_t written_bytes = 0;
    int consecutive_write_failures = 0;
    std::uint64_t last_flush = 0;
    bool attempted = false;
    bool open = false;
    bool closed = false;
    bool warned = false;
    bool routed = false;
};

log_state::log_state() : impl_(std::make_unique<impl>()) {}

log_state::~log_state() = default;

log_state &log_state::instance() {
    static log_state sink;
    return sink;
}

log_state::calendar log_state::now_calendar() {
    const auto instant = std::chrono::system_clock::now();

    const std::time_t seconds = std::chrono::system_clock::to_time_t(instant);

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

std::string log_state::log_head(log_level level, const calendar &stamp) {
    return std::format("[{:04}-{:02}-{:02} {:02}:{:02}:{:02}.{:03}] [{}] ",
                       stamp.year, stamp.month, stamp.day, stamp.hour,
                       stamp.minute, stamp.second, stamp.millisecond,
                       log::level_name(level));
}

void log_state::write(log_level level, std::string_view text) {
    impl_->write(level, text);
}

void log_state::close() { impl_->close(); }
} // namespace manotete::engine::core
