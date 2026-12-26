#ifndef MANOTETE_TESTS_TEST_IMAGE_SCALE_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_IMAGE_SCALE_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::tests::detail {
/// The extent and colour one flat test surface is built from, bundled so the
/// two sizes and the two channel values cannot be handed over in the wrong
/// slots.
struct solid_surface {
    int width = 0;
    int height = 0;
    std::uint8_t red = 0;
    std::uint8_t alpha = 0;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_IMAGE_SCALE_INTERNAL_TYPES_H
