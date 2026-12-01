#include <cstddef>
#include <optional>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"

namespace {

using mano::game::core::remembered_floor_index;
using mano::game::data::floor_height;
using mano::game::data::map;

std::vector<float> three_floors() {
    return {-floor_height, 0.0f, floor_height};
}

} // namespace

TEST_CASE("remembered_floor_index picks the storey the editor opens on",
          "[data]") {
    const std::vector<float> floors = three_floors();

    SECTION("a remembered storey that still exists is reopened") {
        REQUIRE(remembered_floor_index(floors, floors[0]) == 0);
        REQUIRE(remembered_floor_index(floors, floors[1]) == 1);
        REQUIRE(remembered_floor_index(floors, floors[2]) == 2);
    }

    SECTION("storeys are matched by level, not by exact height") {
        REQUIRE(remembered_floor_index(floors, 2.6f) == 2);
        REQUIRE(remembered_floor_index(floors, -0.4f) == 1);
    }

    SECTION("a remembered storey that vanished falls back to the first") {
        REQUIRE(remembered_floor_index(floors, 9.0f) == 0);
        REQUIRE(remembered_floor_index(floors, -12.0f) == 0);
    }

    SECTION("without a remembered storey the first one opens") {
        REQUIRE(remembered_floor_index(floors, std::nullopt) == 0);
    }

    SECTION("a map with no scenes has no storey") {
        REQUIRE(remembered_floor_index({}, 0.0f) == -1);
        REQUIRE(remembered_floor_index({}, std::nullopt) == -1);
    }
}

TEST_CASE("a map can be emptied scene by scene", "[data]") {
    map map_data;
    map_data.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
    map_data.scene_add("b", 0.0f, floor_height, 0.0f, 0.0f);
    map_data.scene_add("c", 0.0f, floor_height, 0.0f, 0.0f);
    map_data.scene_add_adjacent(1, 2);
    map_data.spawn_scene = 2;

    map_data.scene_remove(0);
    REQUIRE(map_data.scenes.size() == 2);
    REQUIRE(map_data.spawn_scene == 1);
    REQUIRE(map_data.scene_is_adjacent(0, 1));

    map_data.scene_remove(0);
    REQUIRE(map_data.scenes.size() == 1);
    REQUIRE(map_data.spawn_scene == 0);
    REQUIRE_FALSE(map_data.scene_is_adjacent(0, 1));

    map_data.scene_remove(1);
    REQUIRE(map_data.scenes.size() == 1);

    map_data.scene_remove(0);
    REQUIRE(map_data.scenes.empty());
    REQUIRE(map_data.spawn_scene == -1);
    REQUIRE(map_data.floors().empty());

    SECTION("an emptied map opens the editor with no storey") {
        REQUIRE(remembered_floor_index(map_data.floors(), floor_height) == -1);
    }

    SECTION("removing from an emptied map changes nothing") {
        map_data.scene_remove(0);
        REQUIRE(map_data.scenes.empty());
        REQUIRE(map_data.spawn_scene == -1);
    }
}
