#include <cstddef>
#include <cstdint>
#include <random>

#include <catch2/catch_test_macros.hpp>

#include "mano/game/play/room.h"
#include "mano/game/ui/menu_scene_choice.h"

namespace {

using mano::game::play::player;
using mano::game::play::room;
using mano::game::ui::choose_scene;

room make_room(int scenes) {
    room state;
    state.map.scenes.resize(static_cast<std::size_t>(scenes));

    return state;
}

void add_player(room &state, std::uint32_t id, int scene) {
    player member;
    member.info.id = id;
    member.info.in_game = 1;
    member.info.joined = 1;
    member.info.scene = scene;
    state.players.push_back(member);
}

} // namespace

TEST_CASE("the camera keeps following the conversation", "[ui][scene-choice]") {
    std::mt19937 random(1234);

    room state = make_room(3);
    add_player(state, 1, 0);

    REQUIRE(choose_scene(state, 0, 0, random) == 0);
    REQUIRE(choose_scene(state, 0, 2, random) == 2);
}

TEST_CASE("an idle camera prefers a scene with people", "[ui][scene-choice]") {
    std::mt19937 random(1234);

    room state = make_room(3);
    add_player(state, 1, 1);

    for (int draw = 0; draw < 64; ++draw) {
        REQUIRE(choose_scene(state, 0, -1, random) == 1);
    }
}

TEST_CASE("an idle camera keeps the watched scene over an empty neighbour",
          "[ui][scene-choice]") {
    std::mt19937 random(1234);

    room state = make_room(2);
    add_player(state, 1, 0);

    REQUIRE(choose_scene(state, 0, -1, random) == -1);
}

TEST_CASE("an idle camera only shows an empty scene when nobody is anywhere",
          "[ui][scene-choice]") {
    std::mt19937 random(1234);

    room state = make_room(3);

    for (int draw = 0; draw < 64; ++draw) {
        const int chosen = choose_scene(state, 1, -1, random);
        REQUIRE(chosen != 1);
        REQUIRE(chosen >= 0);
    }
}

TEST_CASE("a single-scene map keeps the camera still", "[ui][scene-choice]") {
    std::mt19937 random(1234);

    room state = make_room(1);

    REQUIRE(choose_scene(state, 0, -1, random) == -1);
}

TEST_CASE("the first pick lands on a scene with people", "[ui][scene-choice]") {
    std::mt19937 random(1234);

    room state = make_room(3);
    add_player(state, 1, 2);

    for (int draw = 0; draw < 64; ++draw) {
        REQUIRE(choose_scene(state, -1, -1, random) == 2);
    }
}

TEST_CASE("an idle camera rotates among scenes that hold people",
          "[ui][scene-choice]") {
    std::mt19937 random(1234);

    room state = make_room(3);
    add_player(state, 1, 1);
    add_player(state, 2, 2);

    for (int draw = 0; draw < 64; ++draw) {
        const int chosen = choose_scene(state, 0, -1, random);
        REQUIRE((chosen == 1 || chosen == 2));
    }
}

TEST_CASE("an empty map keeps the camera still", "[ui][scene-choice]") {
    std::mt19937 random(1234);

    room state = make_room(0);

    REQUIRE(choose_scene(state, -1, -1, random) == -1);
    REQUIRE(choose_scene(state, -1, 0, random) == -1);
}
