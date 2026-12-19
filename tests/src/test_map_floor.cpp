#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"

namespace {
using manotete::game::core::remembered_floor_index;
using manotete::game::data::floor_height;
using manotete::game::data::map;
} // namespace

TEST_CASE("map floors remember the editor storey and empty scene by scene",
          "[data]") {
    SECTION("remembered_floor_index picks the storey the editor opens on") {
        const std::vector<float> floors = {-floor_height, 0.0F, floor_height};
        REQUIRE(remembered_floor_index(floors, floors.at(2)) == 2);
        REQUIRE(remembered_floor_index(floors, 2.6F) == 2);
        REQUIRE(remembered_floor_index(floors, -0.4F) == 1);
        REQUIRE(remembered_floor_index(floors, 9.0F) == 0);
        REQUIRE(remembered_floor_index(floors, std::nullopt) == 0);
        REQUIRE(!remembered_floor_index({}, 0.0F));
        REQUIRE(!remembered_floor_index({}, std::nullopt));
    }

    SECTION("a map can be emptied scene by scene") {
        map value;
        value.scene_add("a", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});

        value.scene_add("b",
                        {.position = {0.0F, floor_height, 0.0F}, .yaw = 0.0F});

        value.scene_add("c",
                        {.position = {0.0F, floor_height, 0.0F}, .yaw = 0.0F});

        value.scene_add_adjacent(1, 2);
        value.spawn_scene = 2;
        value.scene_remove(0);
        REQUIRE(value.scenes.size() == 2);
        REQUIRE(value.spawn_scene == 1);
        REQUIRE(value.scene_is_adjacent(1, 0));
        value.scene_remove(0);
        REQUIRE(value.spawn_scene == 0);
        REQUIRE_FALSE(value.scene_is_adjacent(0, 1));
        value.scene_remove(1);
        REQUIRE(value.scenes.size() == 1);
        value.scene_remove(0);
        REQUIRE(value.scenes.empty());
        REQUIRE_FALSE(value.spawn_scene.has_value());
        REQUIRE(value.floors().empty());
        value.scene_remove(0);
        REQUIRE(value.scenes.empty());
    }
}
