#include <algorithm>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/play/room.h"

namespace {

using manotete::game::play::listed;
using manotete::game::play::player;
using manotete::game::play::room;

player make_player(std::uint32_t id, std::uint8_t virtual_role, bool in_game,
                   bool joined) {
    player member;
    member.info.id = id;
    member.info.virtual_role = virtual_role;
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
        board.players.push_back(make_player(1, 0, 1, true));
        board.players.push_back(make_player(2, 0, 0, false));
        board.players.push_back(make_player(3, 0, 0, true));
        board.players.push_back(make_player(0x80000000u, 1, 1, true));
        REQUIRE(board.people_count() == 2u);
    }

    SECTION("listed tells a member from a watching presence") {
        REQUIRE(listed(make_player(1, 0, 0, true)));
        REQUIRE(listed(make_player(1, 0, 1, true)));
        REQUIRE_FALSE(listed(make_player(1, 0, 0, false)));
        REQUIRE_FALSE(listed(make_player(0x80000000u, 1, 1, true)));
        player loading = make_player(2, 0, false, true);
        std::copy_n("Alice", 5, loading.info.character_name);
        REQUIRE(listed(loading));
    }
}
