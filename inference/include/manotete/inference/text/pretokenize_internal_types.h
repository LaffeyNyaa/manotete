#ifndef MANOTETE_INFERENCE_TEXT_PRETOKENIZE_INTERNAL_TYPES_H
#define MANOTETE_INFERENCE_TEXT_PRETOKENIZE_INTERNAL_TYPES_H

#include <cstdint>
#include <span>

namespace manotete::inference::text {
/// Position plus the values read from it. The scanners test the same code point
/// repeatedly, so the lookups are taken once per step and passed as one block;
/// bundling them also keeps an index from being exchanged with a flag word.
struct qwen2_step {
    std::span<const std::uint32_t> cpts;
    std::uint64_t pos = 0;
    std::uint32_t cpt = 0;
    std::uint16_t flags = 0;
};

/// Position plus the values read from it, as the qwen2 scanner does.
struct hy_step {
    std::span<const std::uint32_t> cpts;
    std::uint64_t end = 0;
    std::uint64_t pos = 0;
    std::uint32_t cpt = 0;
    std::uint16_t flags = 0;
};
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_PRETOKENIZE_INTERNAL_TYPES_H
