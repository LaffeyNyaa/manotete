#ifndef MANOTETE_INFERENCE_LOG_H
#define MANOTETE_INFERENCE_LOG_H

#include <cstdint>
#include <string_view>

#include "manotete/inference/api.h"

namespace manotete::inference {
using log_callback = manotete_log_callback;

/** Installs the diagnostics sink; a null callback silences all output. Call it
    before creating any model. */
void set_log_callback(log_callback callback, void *userdata);

/** Reports a diagnostic record that carries no values. */
void log_record(manotete_log_level level, manotete_log_stage stage);

/** Reports a diagnostic record that carries a path or a model part name. */
void log_record(manotete_log_level level, manotete_log_stage stage,
                std::string_view text);

/** Reports a diagnostic record that carries up to three integer values. */
void log_record(manotete_log_level level, manotete_log_stage stage,
                std::int64_t first, std::int64_t second = 0,
                std::int64_t third = 0);

/** Reads a monotonic timestamp in milliseconds, to pair with log_elapsed. */
std::uint64_t now_ms();

/** Reports a record that carries the milliseconds spent since start_ms. */
void log_elapsed(manotete_log_level level, manotete_log_stage stage,
                 std::uint64_t start_ms);
} // namespace manotete::inference

#endif // MANOTETE_INFERENCE_LOG_H
