#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/play/room.h"

namespace {
using manotete::game::net::message_player;
using manotete::game::play::listed;
using manotete::game::play::player;
using manotete::game::play::room;
using manotete::game::play::standing_adopted;
using manotete::game::play::standing_anchor;
using manotete::game::play::standing_counts;
using manotete::game::play::standing_group_size;
using manotete::game::play::standing_join_anchor;
using manotete::game::play::standing_leave_anchor;

/// Wire identity of one fixture player: its id and virtual-role tag, bundled so
/// the two integers cannot trade places at a call.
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

message_player make_presence(const stand_seed &seed) {
    message_player presence{};
    presence.id = seed.id;
    presence.stand = seed.stand;
    presence.scene = seed.scene;
    presence.observer = seed.observer ? 1 : 0;
    presence.in_game = seed.in_game ? 1 : 0;
    presence.bot = seed.bot ? 1 : 0;
    return presence;
}

std::vector<message_player> make_room(std::initializer_list<stand_seed> seeds) {
    std::vector<message_player> board;

    for (const stand_seed &seed : seeds) {
        board.push_back(make_presence(seed));
    }

    return board;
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
        REQUIRE(listed(make_player({.id = 1, .virtual_role = 0}, false, true)));
        REQUIRE(listed(make_player({.id = 1, .virtual_role = 0}, true, true)));

        REQUIRE_FALSE(
            listed(make_player({.id = 1, .virtual_role = 0}, false, false)));

        REQUIRE_FALSE(listed(make_player({0x80000000U, 1}, true, true)));
        player loading = make_player({.id = 2, .virtual_role = 0}, false, true);
        std::copy_n("Alice", 5, loading.info.character_name.begin());
        REQUIRE(listed(loading));
    }
}

TEST_CASE("standing groups keep their shape through joins and departures",
          "[play]") {
    SECTION("one anchor names the whole group") {
        const std::vector<message_player> board = make_room({
            {.id = 1},
            {.id = 2, .stand = 1},
            {.id = 3, .stand = 1},
        });

        REQUIRE(standing_anchor(board.at(0)) == 1U);
        REQUIRE(standing_group_size(board, 1U, 0) == 3U);

        player follower;
        follower.info = board.at(2);
        REQUIRE(room::group_key(follower) == 1U);
    }

    SECTION("standing with one member joins its whole group") {
        const std::vector<message_player> board =
            make_room({{.id = 1}, {.id = 2, .stand = 1}, {.id = 3}});

        const std::uint32_t adopt =
            standing_join_anchor(board, board.at(2), board.at(1), 3U);

        REQUIRE(adopt == 1U);

        std::vector<message_player> joined = board;
        joined.at(2).stand = adopt;
        REQUIRE(standing_anchor(joined.at(1)) == standing_anchor(joined.at(2)));
        REQUIRE(standing_group_size(joined, 1U, 0) == 3U);
    }

    SECTION("a group of three admits nobody else") {
        const std::vector<message_player> board = make_room({
            {.id = 1},
            {.id = 2, .stand = 1},
            {.id = 3, .stand = 1},
            {.id = 4},
        });

        REQUIRE(standing_join_anchor(board, board.at(3), board.at(2), 3U) ==
                0U);

        REQUIRE(standing_join_anchor(board, board.at(1), board.at(2), 3U) ==
                1U);
    }

    SECTION("a departure hands the group to the members that stay") {
        const std::vector<message_player> board = make_room({
            {.id = 1},
            {.id = 2, .stand = 1},
            {.id = 3, .stand = 1},
        });

        const std::uint32_t adopt = standing_leave_anchor(board, board.at(0));
        REQUIRE(adopt == 2U);

        std::vector<message_player> left = {board.at(1), board.at(2)};
        left.at(0).stand = standing_adopted(left.at(0), adopt);
        left.at(1).stand = standing_adopted(left.at(1), adopt);
        REQUIRE(standing_group_size(left, adopt, 0) == 2U);
        REQUIRE(standing_leave_anchor(board, board.at(1)) == 0U);
    }

    SECTION("watchers and absent presences stand with nobody") {
        const std::vector<message_player> board = make_room({
            {.id = 1},
            {.id = 2, .observer = true},
            {.id = 3, .scene = 1},
            {.id = 4, .in_game = false},
        });

        REQUIRE_FALSE(standing_counts(board.at(1)));
        REQUIRE_FALSE(standing_counts(board.at(3)));
        REQUIRE(standing_group_size(board, 2U, 0) == 0U);

        REQUIRE(standing_join_anchor(board, board.at(0), board.at(1), 3U) ==
                0U);

        REQUIRE(standing_join_anchor(board, board.at(0), board.at(2), 3U) ==
                0U);
    }

    SECTION("people join a computer player as a group anchor") {
        constexpr std::uint32_t bot_id = 0x40000001U;

        const std::vector<message_player> board = make_room({
            {.id = bot_id, .bot = true},
            {.id = 1},
            {.id = 2},
        });

        REQUIRE(standing_join_anchor(board, board.at(1), board.at(0), 3U) ==
                bot_id);

        REQUIRE(standing_join_anchor(board, board.at(2), board.at(0), 3U) ==
                bot_id);

        std::vector<message_player> joined = board;
        joined.at(1).stand = bot_id;
        joined.at(2).stand = bot_id;
        REQUIRE(standing_group_size(joined, bot_id, 0) == 3U);

        const std::vector<message_player> fourth = make_room({
            {.id = bot_id, .bot = true},
            {.id = 1, .stand = bot_id},
            {.id = 2, .stand = bot_id},
            {.id = 3},
        });

        REQUIRE(standing_join_anchor(fourth, fourth.at(3), fourth.at(0), 3U) ==
                0U);

        REQUIRE(standing_join_anchor(fourth, fourth.at(3), fourth.at(1), 3U) ==
                0U);
    }

    SECTION("a departing computer player keeps its group standing") {
        constexpr std::uint32_t bot_id = 0x40000001U;

        const std::vector<message_player> board = make_room({
            {.id = bot_id, .bot = true},
            {.id = 3, .stand = bot_id},
            {.id = 2, .stand = bot_id},
        });

        const std::uint32_t adopt = standing_leave_anchor(board, board.at(0));
        REQUIRE(adopt == 2U);

        std::vector<message_player> left = {board.at(1), board.at(2)};
        left.at(0).stand = standing_adopted(left.at(0), adopt);
        left.at(1).stand = standing_adopted(left.at(1), adopt);
        REQUIRE(standing_group_size(left, adopt, 0) == 2U);
    }

    SECTION("a bot-only group scatters nobody when a follower leaves") {
        constexpr std::uint32_t bot_id = 0x40000001U;

        const std::vector<message_player> board = make_room({
            {.id = bot_id, .bot = true},
            {.id = 1, .stand = bot_id},
            {.id = 2, .stand = bot_id},
        });

        REQUIRE(standing_leave_anchor(board, board.at(1)) == 0U);
        REQUIRE(standing_group_size(board, bot_id, 0) == 3U);
    }

    SECTION("the room's menu group count includes the bot anchor") {
        constexpr std::uint32_t bot_id = 0x40000001U;

        player anchor;
        anchor.info.id = bot_id;
        anchor.info.in_game = 1;

        player first = make_player({.id = 1, .virtual_role = 0}, true, true);
        first.info.stand = bot_id;

        player second = make_player({.id = 2, .virtual_role = 0}, true, true);
        second.info.stand = bot_id;

        room board;
        board.players.push_back(anchor);
        board.players.push_back(first);
        board.players.push_back(second);

        REQUIRE(room::group_key(first) == bot_id);
        REQUIRE(room::same_group(first, second));
        REQUIRE(board.group_size(bot_id) == 3U);
    }
}
