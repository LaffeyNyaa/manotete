#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/data/model.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_internal.h"
#include "manotete/game/net/server_internal.h"

namespace {
using manotete::game::data::gender_kind;
using manotete::game::data::map;
using manotete::game::net::admit_member;
using manotete::game::net::bot_in_room;
using manotete::game::net::bot_scenes_audible;
using manotete::game::net::bot_status;
using manotete::game::net::bot_utterance_perceived;
using manotete::game::net::join_admission;
using manotete::game::net::member_slots;
using manotete::game::net::orphaned_bot_ids;
using manotete::game::net::server_bot;
using manotete::game::net::server_peer;

map four_scenes() {
    map result;
    result.scene_add("ground-a", {.position = {0.0f, 0.0f, 0.0f}, .yaw = 0.0f});
    result.scene_add("ground-b", {.position = {3.0f, 0.0f, 0.0f}, .yaw = 0.0f});
    result.scene_add("upper-a", {.position = {0.0f, 3.5f, 0.0f}, .yaw = 0.0f});
    result.scene_add("upper-b", {.position = {3.0f, 3.5f, 0.0f}, .yaw = 0.0f});
    result.scene_add_adjacent(0, 1);
    result.scene_add_adjacent(2, 3);
    result.scene_add_adjacent(0, 2);
    return result;
}

server_peer joined_peer(std::uint32_t id) {
    server_peer peer{};
    peer.id = id;
    peer.hello = true;
    peer.ingame = true;
    peer.joined = true;
    return peer;
}

server_bot bot(std::uint32_t id, bot_status status, std::uint32_t provider) {
    server_bot result;
    result.player_id = id;
    result.status = status;
    result.character_name = "Miko";
    result.character.gender = gender_kind::Other;
    result.resource_peer = provider;
    return result;
}
} // namespace

TEST_CASE("a room admits bots across earshot and never across a floor",
          "[net][bots][lobby]") {
    SECTION("a bot perceives across scenes within earshot but never a floor") {
        const map map_data = four_scenes();
        REQUIRE(bot_scenes_audible(map_data, 0, 1));
        REQUIRE_FALSE(bot_scenes_audible(map_data, 0, 2));
        REQUIRE_FALSE(bot_scenes_audible(map_data, 0, 3));

        REQUIRE(bot_utterance_perceived(&map_data, 0, {0}, false));
        REQUIRE_FALSE(bot_utterance_perceived(&map_data, 0, {1}, false));
        REQUIRE(bot_utterance_perceived(&map_data, 0, {1}, true));
        REQUIRE_FALSE(bot_utterance_perceived(&map_data, 0, {3}, true));

        REQUIRE(bot_in_room(bot_status::Joined));
        REQUIRE_FALSE(bot_in_room(bot_status::WaitingSync));
    }

    SECTION("a room admits up to its slot count and returns orphaned slots") {
        REQUIRE(admit_member(false, 0, 1) == join_admission::Joined);
        REQUIRE(admit_member(false, 12, 12) == join_admission::Full);
        REQUIRE(admit_member(true, 12, 12) == join_admission::AlreadyMember);

        std::vector<server_peer> peers{joined_peer(1)};

        std::vector<server_bot> bots{bot(100, bot_status::WaitingSync, 7),
                                     bot(101, bot_status::Joined, 7)};

        REQUIRE(member_slots(peers, bots) == 3);

        REQUIRE(orphaned_bot_ids(bots, 7) == std::vector<std::uint32_t>{100});

        std::erase_if(bots, [](const server_bot &entry) {
            return entry.player_id == 100;
        });

        REQUIRE(member_slots(peers, bots) == 2);
    }
}
