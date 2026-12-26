#ifndef MANOTETE_TESTS_TEST_ROOM_HISTORY_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_ROOM_HISTORY_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::tests::detail {
/// Who spoke one wire history line and what they said. Bundled because a name
/// and its text are both string_views a call could trade silently.
struct line_words {
    std::string_view name;
    std::string_view text;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_ROOM_HISTORY_INTERNAL_TYPES_H
