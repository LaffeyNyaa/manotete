#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mano/game/data/model.h"
#include "mano/game/net/server_bots.h"

namespace {

using mano::game::data::map;
using mano::game::net::bot_in_room;
using mano::game::net::bot_scenes_audible;
using mano::game::net::bot_status;
using mano::game::net::bot_voice_estimate_ms;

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
