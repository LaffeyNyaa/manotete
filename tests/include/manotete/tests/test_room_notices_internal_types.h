#ifndef MANOTETE_TESTS_TEST_ROOM_NOTICES_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_ROOM_NOTICES_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::tests::detail {
/// Wire identities of one fixture player: its nickname and the character it
/// picked. Bundled because both are string_views a call could swap silently.
struct member_names {
    std::string_view nickname;
    std::string_view character;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_ROOM_NOTICES_INTERNAL_TYPES_H
