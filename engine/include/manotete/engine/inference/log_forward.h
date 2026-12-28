#ifndef MANOTETE_ENGINE_INFERENCE_LOG_FORWARD_H
#define MANOTETE_ENGINE_INFERENCE_LOG_FORWARD_H

#include <string_view>

#include "manotete/inference/api.h"

namespace manotete::engine::inference {
/// The localized text key a stage prints; the sentence states which numeric
/// fields it consumes.
std::string_view log_stage_key(manotete_log_stage stage);
} // namespace manotete::engine::inference

#endif // MANOTETE_ENGINE_INFERENCE_LOG_FORWARD_H
