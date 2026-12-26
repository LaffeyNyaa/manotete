#ifndef MANOTETE_INFERENCE_TEXT_UNICODE_DATA_INTERNAL_TYPES_H
#define MANOTETE_INFERENCE_TEXT_UNICODE_DATA_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::inference::text {
/// One entry of the code point flag table: where a run starts and the flags it
/// carries until the next entry.
struct unicode_range {
    std::uint32_t first;
    std::uint16_t flags;
};

/// One entry of the case-fold table: the code point and what it folds to.
struct unicode_pair {
    std::uint32_t first;
    std::uint32_t second;
};
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_UNICODE_DATA_INTERNAL_TYPES_H
