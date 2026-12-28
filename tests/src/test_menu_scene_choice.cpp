#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/play/room.h"
#include "manotete/game/ui/menu_scene_choice.h"

namespace {
struct member_scene {
    std::uint32_t id = 0;
    int scene = 0;
};

using manotete::game::play::player;
using manotete::game::play::room;
using manotete::game::ui::scene_chooser;

room make_room(int scenes) {
    room state;
    state.map.scenes.resize(static_cast<std::size_t>(scenes));
    return state;
}

class scene_choice_fixture {
  public:
    static void add_player(room &state, const member_scene &seed) {
        player member;
        member.info.id = seed.id;
        member.info.in_game = 1;
        member.info.joined = 1;
        member.info.scene = seed.scene;
        state.players.push_back(member);
    }
};
} // namespace

TEST_CASE("scene choice keeps the camera on the conversation",
          "[ui][scene-choice]") {
    std::mt19937 random(static_cast<std::mt19937::result_type>(
        std::hash<std::string_view>{}("scene choice fixture")));

    SECTION("an explicit or adjacent scene wins") {
        room state = make_room(3);
        scene_choice_fixture::add_player(state, {.id = 1, .scene = 0});
        REQUIRE(scene_chooser::choose_scene(state, {0, 0}, random) == 0);
        REQUIRE(scene_chooser::choose_scene(state, {0, 2}, random) == 2);
    }

    SECTION("a player's scene holds the camera") {
        room state = make_room(3);
        scene_choice_fixture::add_player(state, {.id = 1, .scene = 1});
        bool held = true;

        for (int draw = 0; draw < 64; ++draw) {
            held = held && scene_chooser::choose_scene(
                               state, {.current = 0, .speaking = std::nullopt},
                               random) == 1;
        }

        REQUIRE(held);
        room elsewhere = make_room(3);
        scene_choice_fixture::add_player(elsewhere, {.id = 1, .scene = 2});

        REQUIRE(scene_chooser::choose_scene(
                    elsewhere, {std::nullopt, std::nullopt}, random) == 2);
    }

    SECTION("two players offer both of their scenes") {
        room state = make_room(3);
        scene_choice_fixture::add_player(state, {.id = 1, .scene = 1});
        scene_choice_fixture::add_player(state, {.id = 2, .scene = 2});

        REQUIRE(scene_chooser::choose_scene(state, {0, std::nullopt}, random) !=
                0);
    }

    SECTION("the camera never stays on the scene it leaves") {
        room state = make_room(3);
        bool stays_away = true;
        bool stays_valid = true;

        for (int draw = 0; draw < 64; ++draw) {
            const std::optional<int> chosen = scene_chooser::choose_scene(
                state, {.current = 1, .speaking = std::nullopt}, random);

            stays_away = stays_away && chosen != 1;
            stays_valid = stays_valid && chosen.has_value();
        }

        REQUIRE(stays_away);
        REQUIRE(stays_valid);

        REQUIRE_FALSE(
            scene_chooser::choose_scene(make_room(1), {0, std::nullopt}, random)
                .has_value());

        REQUIRE_FALSE(scene_chooser::choose_scene(
                          make_room(0), {std::nullopt, std::nullopt}, random)
                          .has_value());
    }
}
