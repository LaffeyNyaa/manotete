#ifndef MANOTETE_ENGINE_INFERENCE_LOG_FORWARD_H
#define MANOTETE_ENGINE_INFERENCE_LOG_FORWARD_H

#include <cstdint>
#include <string_view>

#include "manotete/inference/api.h"

namespace manotete::engine::inference {
/** The localized text key a stage prints; the sentence states which numeric
    fields it consumes. */
std::string_view log_stage_key(manotete_log_stage stage);

/** Turns one diagnostic record from the inference module into a localized log
    line at the matching severity. */
void forward_log(manotete_log_level level, manotete_log_stage stage,
                 std::int64_t first, std::int64_t second, std::int64_t third,
                 std::string_view text);
} // namespace manotete::engine::inference

#endif // MANOTETE_ENGINE_INFERENCE_LOG_FORWARD_H
