#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>

#include "mano/inference/ops/sampler.h"
#include "mano/inference/translate/translator.h"

namespace mano::inference::translate {

/**
 * Tokenizes the request, runs the generation loop and postprocesses the
 * result through the model public interface.
 */
std::string generate(translator &model, text::tokenizer &tok,
                     std::string_view text, std::string_view target_language,
                     std::span<const term_view> terms,
                     const ops::sampler_params &params,
                     std::uint32_t vocab_size, std::uint32_t context_size,
                     const float *logits,
                     const std::function<bool()> &cancelled);

} // namespace mano::inference::translate
