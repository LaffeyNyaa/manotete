#include <algorithm>

#include <catch2/catch_test_macros.hpp>

#include "mano/game/play/room.h"

namespace {

using mano::game::play::listed;
using mano::game::play::player;
using mano::game::play::room;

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

TEST_CASE("people_count counts only the players who entered the room",
          "[play]") {
    room board;
    board.capacity = 13;

    board.players.push_back(make_player(1, 0, 1, true));
    board.players.push_back(make_player(2, 0, 0, false));
    board.players.push_back(make_player(3, 0, 0, true));
    board.players.push_back(make_player(0x80000000u, 1, 1, true));

    REQUIRE(board.people_count() == 2u);

    room roles;
    roles.capacity = 13;
    roles.players.push_back(make_player(1, 0, 1, true));

    for (std::uint32_t index = 0; index < 4; ++index) {
        roles.players.push_back(make_player(0x80000000u + index, 1, 1, true));
    }

    REQUIRE(roles.people_count() == 1u);
}

TEST_CASE("listed tells a member from a watching presence", "[play]") {
    REQUIRE(listed(make_player(1, 0, 0, true)));
    REQUIRE(listed(make_player(1, 0, 1, true)));

    REQUIRE_FALSE(listed(make_player(1, 0, 0, false)));
    REQUIRE_FALSE(listed(make_player(1, 0, 1, false)));
    REQUIRE_FALSE(listed(make_player(0x80000000u, 1, 1, true)));
}

TEST_CASE("a joined member who picked a character but has not loaded is still "
          "listed",
          "[play]") {
    player loading = make_player(2, 0, false, true);

    std::copy_n("Alice", 5, loading.info.character_name);

    REQUIRE(loading.info.in_game == 0);
    REQUIRE(listed(loading));
}
