#include <cstddef>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/data/model.h"
#include "manotete/game/ui/scene_adjacency.h"

namespace {

using manotete::game::data::map;
using manotete::game::ui::scene_candidate_indices;
using manotete::game::ui::scene_candidate_signature;
using manotete::game::ui::scene_has_candidates;

map three_scenes() {
    map result;
    result.id = "m";
    result.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
    result.scene_add("b", 0.0f, 0.0f, 0.0f, 0.0f);
    result.scene_add("c", 0.0f, 0.0f, 0.0f, 0.0f);
    return result;
}

} // namespace

TEST_CASE("scene candidates and signatures track adjacency", "[ui][scene]") {
    map map_data = three_scenes();

    for (std::size_t index = 0; index < map_data.scenes.size(); ++index) {
        REQUIRE(scene_has_candidates(map_data, index) ==
                !scene_candidate_indices(map_data, index).empty());
    }

    map_data.scene_add_adjacent(0, 1);
    map_data.scene_add_adjacent(0, 2);
    REQUIRE_FALSE(scene_has_candidates(map_data, 0));
    REQUIRE(scene_candidate_indices(map_data, 0).empty());
    REQUIRE(scene_has_candidates(map_data, 1));

    map_data = three_scenes();
    const std::string initial = scene_candidate_signature(map_data, 0);
    REQUIRE_FALSE(initial.empty());
    REQUIRE(initial == scene_candidate_signature(map_data, 0));
    REQUIRE(initial != scene_candidate_signature(map_data, 1));
    map_data.scenes[0].name = "renamed";
    map_data.scene_add_adjacent(1, 2);
    REQUIRE(scene_candidate_signature(map_data, 0) == initial);
    map_data.scene_add_adjacent(0, 1);
    const std::string linked = scene_candidate_signature(map_data, 0);
    REQUIRE(linked != initial);
    const auto candidates = scene_candidate_indices(map_data, 0);
    REQUIRE(candidates.size() == 1);
    REQUIRE(candidates.front() == 2);
    map_data.scene_add("d", 0.0f, 0.0f, 0.0f, 0.0f);
    REQUIRE(scene_candidate_signature(map_data, 0) != linked);
}
