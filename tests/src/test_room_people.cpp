#include <algorithm>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/play/room.h"

namespace {
using manotete::game::play::listed;
using manotete::game::play::player;
using manotete::game::play::room;

/** Wire identity of one fixture player: its id and virtual-role tag, bundled so
    the two integers cannot trade places at a call. */
struct member_seed {
    std::uint32_t id = 0;
    std::uint8_t virtual_role = 0;
};

player make_player(const member_seed &seed, bool in_game, bool joined) {
    player member;
    member.info.id = seed.id;
    member.info.virtual_role = seed.virtual_role;
    member.info.in_game = in_game ? 1 : 0;
    member.info.joined = joined ? 1 : 0;
    return member;
}
} // namespace

TEST_CASE("the room counts and lists only the players who entered it",
          "[play]") {
    SECTION("people_count skips watchers and unjoined presences") {
        room board;
        board.capacity = 13;

        board.players.push_back(
            make_player({.id = 1, .virtual_role = 0}, true, true));

        board.players.push_back(
            make_player({.id = 2, .virtual_role = 0}, false, false));

        board.players.push_back(
            make_player({.id = 3, .virtual_role = 0}, false, true));

        board.players.push_back(
            make_player({.id = 0x80000000U, .virtual_role = 1}, true, true));

        REQUIRE(board.people_count() == 2U);
    }

    SECTION("listed tells a member from a watching presence") {
        REQUIRE(listed(make_player({1, 0}, false, true)));
        REQUIRE(listed(make_player({1, 0}, true, true)));
        REQUIRE_FALSE(listed(make_player({1, 0}, false, false)));
        REQUIRE_FALSE(listed(make_player({0x80000000U, 1}, true, true)));
        player loading = make_player({.id = 2, .virtual_role = 0}, false, true);
        std::copy_n("Alice", 5, loading.info.character_name.begin());
        REQUIRE(listed(loading));
    }
}
