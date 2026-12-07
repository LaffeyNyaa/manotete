#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mano/game/data/model.h"
#include "mano/game/net/server_bots.h"
#include "mano/game/net/server_bots_internal.h"
#include "mano/game/net/server_internal.h"

namespace {

using mano::game::data::gender_kind;
using mano::game::data::map;
using mano::game::net::admit_member;
using mano::game::net::bot_display_name;
using mano::game::net::bot_in_room;
using mano::game::net::bot_presence;
using mano::game::net::bot_presences;
using mano::game::net::bot_scenes_audible;
using mano::game::net::bot_status;
using mano::game::net::bot_utterance_perceived;
using mano::game::net::bot_voice_estimate_ms;
using mano::game::net::join_admission;
using mano::game::net::member_slots;
using mano::game::net::name_capacity;
using mano::game::net::orphaned_bot_ids;
using mano::game::net::server_bot;
using mano::game::net::server_peer;
using mano::game::net::server_role;
using mano::game::net::wire_copy;

/** Two scenes on one floor and two scenes one floor apart; the same-floor
    pair stands within earshot while the upper pair crosses a ceiling. */
map four_scenes() {
    map result;
    result.scene_add("ground-a", 0.0f, 0.0f, 0.0f, 0.0f);
    result.scene_add("ground-b", 3.0f, 0.0f, 0.0f, 0.0f);
    result.scene_add("upper-a", 0.0f, 3.5f, 0.0f, 0.0f);
    result.scene_add("upper-b", 3.0f, 3.5f, 0.0f, 0.0f);
    result.scene_add_adjacent(0, 1);
    result.scene_add_adjacent(2, 3);
    result.scene_add_adjacent(0, 2);
    return result;
}

/** Ground scenes at 0 m, 3 m and 6 m plus one half a floor up, so the hearing
    matrix covers in range, out of range and the ceiling in between. */
map perception_scenes() {
    map result;
    result.scene_add("ground-a", 0.0f, 0.0f, 0.0f, 0.0f);
    result.scene_add("ground-b", 3.0f, 0.0f, 0.0f, 0.0f);
    result.scene_add("ground-far", 6.0f, 0.0f, 0.0f, 0.0f);
    result.scene_add("upper-a", 0.0f, 3.5f, 0.0f, 0.0f);
    return result;
}

server_peer standing_peer(std::uint32_t id, std::int32_t scene,
                          std::string_view character) {
    server_peer peer{};
    peer.id = id;
    peer.hello = true;
    peer.ingame = true;
    peer.info.scene = scene;
    wire_copy(peer.info.character_name, name_capacity, character);
    return peer;
}

server_bot standing_bot(std::uint32_t id, std::int32_t scene,
                        std::string_view character,
                        gender_kind gender = gender_kind::Other) {
    server_bot bot;
    bot.player_id = id;
    bot.status = bot_status::Joined;
    bot.character_name = std::string{character};
    bot.character.gender = gender;
    bot.info.scene = scene;
    return bot;
}

server_role placeholder_role(std::int32_t scene, std::string_view character) {
    server_role role;
    role.unique = true;
    role.info.scene = scene;
    wire_copy(role.info.character_name, name_capacity, character);
    return role;
}

} // namespace

TEST_CASE("a voice crosses linked scenes on one floor", "[net][bots]") {
    const map map_data = four_scenes();

    REQUIRE(bot_scenes_audible(map_data, 0, 0));
    REQUIRE(bot_scenes_audible(map_data, 0, 1));
    REQUIRE(bot_scenes_audible(map_data, 1, 0));
    REQUIRE(bot_scenes_audible(map_data, 2, 3));
}

TEST_CASE("a ceiling separates linked scenes on different floors",
          "[net][bots]") {
    const map map_data = four_scenes();

    REQUIRE_FALSE(bot_scenes_audible(map_data, 0, 2));
    REQUIRE_FALSE(bot_scenes_audible(map_data, 2, 0));
}

TEST_CASE("scenes a floor apart never hear each other, linked or not",
          "[net][bots]") {
    const map map_data = four_scenes();

    REQUIRE_FALSE(bot_scenes_audible(map_data, 0, 3));
    REQUIRE_FALSE(bot_scenes_audible(map_data, 1, 2));
}

TEST_CASE("a scene index outside the map hears nothing", "[net][bots]") {
    const map map_data = four_scenes();

    REQUIRE_FALSE(bot_scenes_audible(map_data, -1, 0));
    REQUIRE_FALSE(bot_scenes_audible(map_data, 0, -1));
    REQUIRE_FALSE(bot_scenes_audible(map_data, 0, 4));
}

TEST_CASE("the voice estimate counts nothing without synthesis",
          "[net][bots]") {
    REQUIRE(bot_voice_estimate_ms("hello", false) == 0);
    REQUIRE(bot_voice_estimate_ms("", true) == 0);
}

TEST_CASE("the voice estimate pays more per glyph for CJK than for Latin",
          "[net][bots]") {
    REQUIRE(bot_voice_estimate_ms("hello", true) == 375);
    REQUIRE(bot_voice_estimate_ms("\u4f60\u597d", true) == 600);
    REQUIRE(bot_voice_estimate_ms("\u4f60a", true) == 375);
    REQUIRE(bot_voice_estimate_ms("hi", true) == 200);
}

TEST_CASE("a bot acting on its finished brain call is still in the room",
          "[net][bots]") {
    REQUIRE(bot_in_room(bot_status::Joined));
    REQUIRE(bot_in_room(bot_status::Thinking));
}

TEST_CASE("a bot that never entered or already left the room may not act",
          "[net][bots]") {
    REQUIRE_FALSE(bot_in_room(bot_status::WaitingSync));
    REQUIRE_FALSE(bot_in_room(bot_status::Removed));
}

TEST_CASE("without synthesis only the speaker's scene perceives the utterance",
          "[net][bots]") {
    const map map_data = perception_scenes();

    REQUIRE(bot_utterance_perceived(&map_data, 0, {0}, false));
    REQUIRE(bot_utterance_perceived(&map_data, 0, {1, 0}, false));
    REQUIRE_FALSE(bot_utterance_perceived(&map_data, 0, {1}, false));
    REQUIRE_FALSE(bot_utterance_perceived(&map_data, 0, {}, false));
}

TEST_CASE("synthesized speech is perceived across every scene within earshot",
          "[net][bots]") {
    const map map_data = perception_scenes();

    REQUIRE(bot_utterance_perceived(&map_data, 0, {0}, true));
    REQUIRE(bot_utterance_perceived(&map_data, 0, {1}, true));
    REQUIRE_FALSE(bot_utterance_perceived(&map_data, 0, {2}, true));
    REQUIRE_FALSE(bot_utterance_perceived(&map_data, 0, {3}, true));
    REQUIRE(bot_utterance_perceived(&map_data, 0, {3, 2, 1}, true));
}

TEST_CASE("a listener scene outside the map perceives nothing", "[net][bots]") {
    const map map_data = perception_scenes();

    REQUIRE_FALSE(bot_utterance_perceived(&map_data, 0, {4}, true));
    REQUIRE_FALSE(bot_utterance_perceived(&map_data, 9, {9}, false));
}

TEST_CASE("a room without a map keeps the same-scene rule", "[net][bots]") {
    REQUIRE(bot_utterance_perceived(nullptr, 0, {0}, true));
    REQUIRE_FALSE(bot_utterance_perceived(nullptr, 0, {1}, true));
}

TEST_CASE("only standing players and bots can perceive a bot's utterance",
          "[net][bots]") {
    std::vector<server_peer> peers;

    peers.push_back(standing_peer(1, 0, "Alice"));

    server_peer watcher = standing_peer(2, 0, "Watcher");
    watcher.observer = true;
    peers.push_back(watcher);

    server_peer browsing = standing_peer(3, 0, "Browsing");
    browsing.ingame = false;
    peers.push_back(browsing);

    server_peer leaving = standing_peer(4, 0, "Leaving");
    leaving.disconnect_at = 1;
    peers.push_back(leaving);

    std::vector<server_bot> bots;

    bots.push_back(standing_bot(100, 0, "Miko", gender_kind::Female));
    bots.push_back(standing_bot(101, 1, "Kaguya", gender_kind::Male));

    server_bot waiting = standing_bot(102, 0, "Waiting", gender_kind::Other);
    waiting.status = bot_status::WaitingSync;
    bots.push_back(waiting);

    std::vector<server_role> roles;

    server_role unclaimed = placeholder_role(0, "Ghost");
    roles.push_back(unclaimed);

    server_role held = placeholder_role(1, "Held");
    held.holder = 1;
    roles.push_back(held);

    const std::vector<bot_presence> presences =
        bot_presences(peers, bots, roles, nullptr, 100);

    std::vector<std::int32_t> listening;

    for (const bot_presence &presence : presences) {
        if (presence.perceives) {
            listening.push_back(presence.scene);
        }
    }

    REQUIRE(listening == std::vector<std::int32_t>{0, 1});

    const auto find_presence = [&presences](std::string_view name) {
        return std::find_if(presences.begin(), presences.end(),
                            [name](const bot_presence &presence) {
                                return presence.name == name;
                            });
    };

    const auto miko = find_presence(bot_display_name(bots[0]));

    REQUIRE(miko == presences.end());

    const auto kaguya = find_presence(bot_display_name(bots[1]));

    REQUIRE(kaguya != presences.end());
    REQUIRE(kaguya->gender == gender_kind::Male);

    const auto alice = find_presence("Alice");

    REQUIRE(alice != presences.end());
    REQUIRE(alice->gender == gender_kind::Other);

    const auto visible = find_presence("Ghost");

    REQUIRE(visible != presences.end());
    REQUIRE(visible->scene == 0);
    REQUIRE(visible->gender == gender_kind::Other);
    REQUIRE_FALSE(visible->perceives);

    REQUIRE(bot_presences(peers, bots, roles).size() == 4);
}

TEST_CASE("a room admits a new member only while a slot is free",
          "[net][lobby]") {
    REQUIRE(admit_member(false, 0, 1) == join_admission::Joined);
    REQUIRE(admit_member(false, 11, 12) == join_admission::Joined);
    REQUIRE(admit_member(false, 12, 12) == join_admission::Full);
    REQUIRE(admit_member(false, 13, 12) == join_admission::Full);
}

TEST_CASE("a member already in the room is never refused for capacity",
          "[net][lobby]") {
    REQUIRE(admit_member(true, 12, 12) == join_admission::AlreadyMember);
    REQUIRE(admit_member(true, 13, 12) == join_admission::AlreadyMember);
}

TEST_CASE("the member count shares one list between players and bots",
          "[net][lobby]") {
    std::vector<server_peer> peers;

    server_peer member = standing_peer(1, 0, "Alice");
    member.joined = true;
    peers.push_back(member);

    server_peer previewing = standing_peer(2, 0, "Previewing");
    peers.push_back(previewing);

    server_peer leaving = standing_peer(3, 0, "Leaving");
    leaving.joined = true;
    leaving.disconnect_at = 1;
    peers.push_back(leaving);

    const std::vector<server_bot> bots{standing_bot(100, 0, "Miko"),
                                       standing_bot(101, 1, "Kaguya")};

    REQUIRE(member_slots(peers, bots) == 3);
}

TEST_CASE("a provider's disconnect orphans only the bots still waiting on it",
          "[net][bots]") {
    server_bot waiting_remote = standing_bot(100, 0, "Remote");
    waiting_remote.status = bot_status::WaitingSync;
    waiting_remote.resource_peer = 7;

    server_bot waiting_room = standing_bot(101, 0, "Local");
    waiting_room.status = bot_status::WaitingSync;
    waiting_room.resource_peer = 0;

    server_bot joined_remote = standing_bot(102, 0, "Joined");
    joined_remote.resource_peer = 7;

    server_bot waiting_other = standing_bot(103, 0, "Other");
    waiting_other.status = bot_status::WaitingSync;
    waiting_other.resource_peer = 8;

    const std::vector<server_bot> bots{waiting_remote, waiting_room,
                                       joined_remote, waiting_other};

    REQUIRE(orphaned_bot_ids(bots, 7) == std::vector<std::uint32_t>{100});
    REQUIRE(orphaned_bot_ids(bots, 0).empty());
    REQUIRE(orphaned_bot_ids(bots, 9).empty());
}

TEST_CASE("removing a provider's waiting bots returns their slots",
          "[net][bots][lobby]") {
    std::vector<server_peer> peers;

    server_peer member = standing_peer(1, 0, "Alice");
    member.joined = true;
    peers.push_back(member);

    server_bot waiting_remote = standing_bot(100, 0, "Remote");
    waiting_remote.status = bot_status::WaitingSync;
    waiting_remote.resource_peer = 7;

    std::vector<server_bot> bots{waiting_remote};

    REQUIRE(member_slots(peers, bots) == 2);

    const std::vector<std::uint32_t> removed = orphaned_bot_ids(bots, 7);

    std::erase_if(bots, [&removed](const server_bot &bot) {
        return std::find(removed.begin(), removed.end(), bot.player_id) !=
               removed.end();
    });

    REQUIRE(member_slots(peers, bots) == 1);
}
