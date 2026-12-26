#ifndef MANOTETE_TESTS_TEST_VOICE_NORMALIZE_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_VOICE_NORMALIZE_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::tests::detail {
struct block_shape {
    std::uint32_t milliseconds = 0;
    float amplitude = 0.0F;
    float offset = 0.0F;
    bool spike = false;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_VOICE_NORMALIZE_INTERNAL_TYPES_H
