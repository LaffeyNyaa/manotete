#ifndef MANOTETE_INFERENCE_TRANSLATE_GENERATION_H
#define MANOTETE_INFERENCE_TRANSLATE_GENERATION_H

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>

#include "manotete/inference/ops/sampler.h"
#include "manotete/inference/translate/translator.h"

namespace manotete::inference::translate {
/** Packed so a generation call can never trade the vocabulary size for the
    context budget. */
struct model_limits {
    std::uint32_t vocab_size;
    std::uint32_t context_size;
};

std::string generate(translator &model, text::tokenizer &tok,
                     std::string_view text, std::string_view target_language,
                     std::span<const term_view> terms,
                     const ops::sampler_params &params,
                     const model_limits &limits, const float *logits,
                     const std::function<bool()> &cancelled);
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_TRANSLATE_GENERATION_H
