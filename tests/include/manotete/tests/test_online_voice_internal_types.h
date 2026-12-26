#ifndef MANOTETE_TESTS_TEST_ONLINE_VOICE_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_ONLINE_VOICE_INTERNAL_TYPES_H

#include <cstddef>

namespace manotete::tests::detail {
/// One little-endian integer field of the wav header: where it starts and how
/// wide it is. Bundled so an offset cannot land in the width's slot.
struct uint_field {
    std::size_t offset = 0;
    int width = 0;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_ONLINE_VOICE_INTERNAL_TYPES_H
