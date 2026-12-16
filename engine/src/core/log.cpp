#include "manotete/engine/core/log.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <ctime>
#include <exception>
#include <format>
#include <iterator>
#include <memory>
#include <mutex>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"

#include "locales_embedded.h"

namespace manotete::engine::core {
namespace {
constexpr std::size_t max_log_files = 8;

/** The folder the log files live in, under the user data directory. A view
    because it is only ever joined onto that directory. */
constexpr std::string_view log_subdirectory = "logs";

struct calendar {
    int year = 1970;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int millisecond = 0;
};

calendar now_calendar() {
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

std::string log_head(log_level level, const calendar &stamp) {
    return std::format("[{:04}-{:02}-{:02} {:02}:{:02}:{:02}.{:03}] [{}] ",
                       stamp.year, stamp.month, stamp.day, stamp.hour,
                       stamp.minute, stamp.second, stamp.millisecond,
                       log_level_name(level));
}

std::string log_directory() {
    const std::string base = platform::pref_directory();

    if (base.empty()) {
        return {};
    }

    return platform::file::join(base, log_subdirectory);
}

std::string log_file_name(const calendar &stamp) {
    /* The token keeps two windows launched in the same second apart: both would
       otherwise append to one file and interleave their lines. The timestamp
       stays the fixed-width prefix, so the newest-first name sort that keeps
       the most recent files is unaffected. */
    return std::format("{:04}{:02}{:02}-{:02}{:02}{:02}-{:03}-{}.log",
                       stamp.year, stamp.month, stamp.day, stamp.hour,
                       stamp.minute, stamp.second, stamp.millisecond,
                       platform::file::random_token(6));
}

/** Removes every log file older than the newest `max_log_files` of them. */
void prune_logs(const std::string &directory, const std::string &current) {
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
        std::views::counted(found.get(), static_cast<std::ptrdiff_t>(count)) |
            std::views::filter(present),
        std::back_inserter(names),
        [](const char *name) { return std::string(name); });

    if (names.size() <= max_log_files) {
        return;
    }

    std::ranges::sort(names,
                      [](const std::string &left, const std::string &right) {
                          return left > right;
                      });

    std::ranges::for_each(names | std::views::drop(max_log_files),
                          [&directory, &current](const std::string &name) {
                              if (name == current) {
                                  return;
                              }

                              platform::file::remove_quiet(
                                  platform::file::join(directory, name));
                          });
}

/** Writes one composed line straight to the console. The game's own lines
    never pass through SDL's logger, so the console shows them exactly as the
    log file does, without a duplicated priority prefix. */
void console_write(log_level level, const std::string &line) {
    std::FILE *out = level == log_level::Info ? stdout : stderr;

    (void)std::fputs(line.c_str(), out);
    (void)std::fputs("\n", out);
    (void)std::fflush(out);
}

void print_console(log_level level, const std::vector<std::string> &lines) {
    std::ranges::for_each(lines, [level](const std::string &line) {
        console_write(level, line);
    });
}

void append_line(SDL_IOStream *stream, const std::string &line) {
    SDL_WriteIO(stream, line.data(), line.size());
    SDL_WriteIO(stream, "\n", 1);
    SDL_FlushIO(stream);
}

/** Routes the messages other SDL users log into the same console and file, so
    nothing the engine libraries report can silently disappear. */
void SDLCALL sdl_log_output(void *userdata, int category,
                            SDL_LogPriority priority, const char *message) {
    (void)userdata;

    if (message == nullptr) {
        return;
    }

    log_level level = log_level::Info;

    if (priority == SDL_LOG_PRIORITY_WARN) {
        level = log_level::Warning;
    } else if (priority == SDL_LOG_PRIORITY_ERROR ||
               priority == SDL_LOG_PRIORITY_CRITICAL) {
        level = log_level::Error;
    }

    const std::string tagged = std::format("[SDL:{}] {}", category, message);

    log_write(level, tagged);
}

class log_state {
  public:
    void write(log_level level, std::string_view text) {
        try {
            const std::scoped_lock lock(mutex_);

            if (!routed_) {
                routed_ = true;
                SDL_SetLogOutputFunction(sdl_log_output, nullptr);
            }

            const std::vector<std::string> lines =
                log_format_lines(level, text);

            print_console(level, lines);

            if (!attempted_) {
                attempted_ = true;
                open_ = open_file(now_calendar());

                if (!open_) {
                    warn_open_failure();
                }
            }

            if (open_ && stream_ != nullptr) {
                std::ranges::for_each(lines, [this](const std::string &line) {
                    append_line(stream_, line);
                });
            }
        } catch (...) {
            /* A record must never escape through the logger, and the logger
               cannot report its own failure, so the file sink is abandoned and
               every later line stays console-only. */
            open_ = false;
        }
    }

    void close() {
        try {
            const std::scoped_lock lock(mutex_);
            closed_ = true;

            if (stream_ != nullptr) {
                SDL_FlushIO(stream_);
                SDL_CloseIO(stream_);
                stream_ = nullptr;
            }

            open_ = false;
        } catch (...) {
            /* The lock itself is the only thing here that can throw, so the
               stream stays open; marking the log closed still stops every
               later write from reaching it. */
            closed_ = true;
            open_ = false;
        }
    }

  private:
    bool open_file(const calendar &stamp) {
        if (closed_) {
            return false;
        }

        const std::string directory = log_directory();

        if (directory.empty() || !platform::file::make_dir(directory)) {
            return false;
        }

        const std::string name = log_file_name(stamp);
        const std::string path = platform::file::join(directory, name);

        stream_ = SDL_IOFromFile(path.c_str(), "a");

        if (stream_ == nullptr) {
            return false;
        }

        prune_logs(directory, name);
        return true;
    }

    /** Reports a failed open once, on the console only. */
    void warn_open_failure() {
        if (warned_) {
            return;
        }

        warned_ = true;

        const std::string text =
            i18n::format(i18n::key::logFileUnavailable, SDL_GetError());

        print_console(log_level::Warning,
                      log_format_lines(log_level::Warning, text));
    }

    /** Recursive because a failed log-directory creation is itself logged, so
        that record re-enters `write` on the same thread while the first one
        still holds the lock. */
    std::recursive_mutex mutex_;

    SDL_IOStream *stream_ = nullptr;
    bool attempted_ = false;
    bool open_ = false;
    bool closed_ = false;
    bool warned_ = false;
    bool routed_ = false;
};

log_state &state() {
    static log_state instance;
    return instance;
}
} // namespace

std::string_view log_level_name(log_level level) {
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

std::vector<std::string> log_format_lines(log_level level,
                                          std::string_view text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.remove_suffix(1);
    }

    const std::string head = log_head(level, now_calendar());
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

void log_write(log_level level, std::string_view text) {
    state().write(level, text);
}

void log_message(log_level level, std::string_view key) {
    const std::string text(i18n::tr(key));
    log_write(level, text);
}

void log_close() { state().close(); }
} // namespace manotete::engine::core
