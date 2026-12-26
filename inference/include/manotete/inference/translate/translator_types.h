#ifndef MANOTETE_INFERENCE_TRANSLATE_TRANSLATOR_TYPES_H
#define MANOTETE_INFERENCE_TRANSLATE_TRANSLATOR_TYPES_H

#include <cstdint>
#include <string_view>

namespace manotete::inference::translate {
struct term_view {
    std::string_view source;
    std::string_view target;
};

/// Packed so a request can never feed the utterance to a language slot.
struct translation_request {
    std::string_view text;
    std::string_view source_language;
    std::string_view target_language;
};

/// Packed so a generation call can never trade the vocabulary size for the
/// context budget.
struct model_limits {
    std::uint32_t vocab_size;
    std::uint32_t context_size;
};
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_TRANSLATE_TRANSLATOR_TYPES_H
