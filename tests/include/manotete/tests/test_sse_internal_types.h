#ifndef MANOTETE_TESTS_TEST_SSE_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_SSE_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::tests::detail {
/// One SSE frame and the payload expected back. Bundled because two adjacent
/// string_views could trade places at a call without any type error.
struct feed_case {
    std::string_view bytes;
    std::string_view data;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_SSE_INTERNAL_TYPES_H
