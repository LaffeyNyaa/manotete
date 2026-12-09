#include <cstddef>
#include <cstdint>
#include <random>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/play/room.h"
#include "manotete/game/ui/menu_scene_choice.h"

namespace {

using manotete::game::play::player;
using manotete::game::play::room;
using manotete::game::ui::choose_scene;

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

TEST_CASE("scene choice keeps the camera on the conversation",
          "[ui][scene-choice]") {
    std::mt19937 random(1234);
    room state = make_room(3);
    add_player(state, 1, 0);
    REQUIRE(choose_scene(state, 0, 0, random) == 0);
    REQUIRE(choose_scene(state, 0, 2, random) == 2);

    state = make_room(3);
    add_player(state, 1, 1);

    for (int draw = 0; draw < 64; ++draw) {
        REQUIRE(choose_scene(state, 0, -1, random) == 1);
    }

    state = make_room(2);
    add_player(state, 1, 0);
    REQUIRE(choose_scene(state, 0, -1, random) == -1);

    state = make_room(3);

    for (int draw = 0; draw < 64; ++draw) {
        const int chosen = choose_scene(state, 1, -1, random);
        REQUIRE(chosen != 1);
        REQUIRE(chosen >= 0);
    }

    state = make_room(1);
    REQUIRE(choose_scene(state, 0, -1, random) == -1);

    state = make_room(3);
    add_player(state, 1, 2);

    for (int draw = 0; draw < 64; ++draw) {
        REQUIRE(choose_scene(state, -1, -1, random) == 2);
    }

    state = make_room(3);
    add_player(state, 1, 1);
    add_player(state, 2, 2);

    for (int draw = 0; draw < 64; ++draw) {
        const int chosen = choose_scene(state, 0, -1, random);
        REQUIRE((chosen == 1 || chosen == 2));
    }

    state = make_room(0);
    REQUIRE(choose_scene(state, -1, -1, random) == -1);
    REQUIRE(choose_scene(state, -1, 0, random) == -1);
}
