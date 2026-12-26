#ifndef MANOTETE_TESTS_TEST_ROOM_PEOPLE_INTERNAL_TYPES_H
#define MANOTETE_TESTS_TEST_ROOM_PEOPLE_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::tests::detail {
/// Wire identity of one fixture player: its id and virtual-role tag, bundled so
/// the two integers cannot trade places at a call.
struct member_seed {
    std::uint32_t id = 0;
    std::uint8_t virtual_role = 0;
};

/// Standing fixture: one presence's identity, the group pointer it carries, the
/// scene it stands in, and which presences are on the stage at all.
struct stand_seed {
    std::uint32_t id = 0;
    std::uint32_t stand = 0;
    std::int32_t scene = 0;
    bool observer = false;
    bool in_game = true;
    bool bot = false;
};
} // namespace manotete::tests::detail

#endif // MANOTETE_TESTS_TEST_ROOM_PEOPLE_INTERNAL_TYPES_H
