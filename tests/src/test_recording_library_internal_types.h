#ifndef MANOTETE_TESTS_TEST_RECORDING_LIBRARY_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_RECORDING_LIBRARY_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::tests::detail {
/// Where a fixture recording sits on the timeline. Bundled so a start can never
/// land in the duration's slot.
struct span_ms {
    std::int64_t start_ms = 0;
    std::uint64_t duration_ms = 0;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_RECORDING_LIBRARY_INTERNAL_TYPES_H
