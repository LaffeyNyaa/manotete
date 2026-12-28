#ifndef MANOTETE_ENGINE_CORE_LOG_STATE_H
#define MANOTETE_ENGINE_CORE_LOG_STATE_H

#include <memory>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"

namespace manotete::engine::core {
/// The one sink every record reaches: it routes SDL's own logging, keeps the
/// open log file and decides when that file is flushed.
class log_state {
  public:
    /// @return The process's sink, opened on first use.
    static log_state &instance();

    log_state(const log_state &) = delete;
    log_state &operator=(const log_state &) = delete;
    log_state(log_state &&) = delete;
    log_state &operator=(log_state &&) = delete;

    ~log_state();

    /// One record's wall-clock time, split into the fields the log head prints.
    struct calendar {
        int year = 1970;
        int month = 1;
        int day = 1;
        int hour = 0;
        int minute = 0;
        int second = 0;
        int millisecond = 0;
    };

    /// @return The current wall-clock time split into calendar fields.
    static calendar now_calendar();

    /// @return The `[time] [LEVEL] ` prefix every line of one record carries.
    /// @throws std::bad_alloc when the prefix cannot be allocated.
    static std::string log_head(log_level level, const calendar &stamp);

    /// Writes one record to the console and to the log file, opening that file
    /// on the first record; a failed open leaves the sink console-only.
    void write(log_level level, std::string_view text);

    /// Flushes and closes the log file, so later records stay console-only.
    void close();

  private:
    log_state();

    static void SDLCALL sdl_log_output(void *userdata, int category,
                                       SDL_LogPriority priority,
                                       const char *message);

    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_LOG_STATE_H
