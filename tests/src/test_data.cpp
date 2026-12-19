#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/data/model.h"

namespace {
using namespace manotete::game::data;

map two_scene_map() {
    map value;
    value.scene_add("a", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
    value.scene_add("b", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
    return value;
}
} // namespace

TEST_CASE("a character keeps its expression, term and preset lists", "[data]") {
    SECTION("the three lists add, remove and move") {
        character entry;
        entry.expression_add("普通", "a.webp");
        entry.expression_add("笑", "b.webp");
        entry.expression_remove(0);
        REQUIRE(entry.expressions.size() == 1);
        REQUIRE(entry.expressions.at(0).name == "笑");

        entry.expressions = {
            {.name = "普通", .sprite = "a.webp"},
            {.name = "笑", .sprite = "b.webp"},
            {.name = "哭", .sprite = "c.webp"},
        };

        entry.expression_move(0, 2);

        REQUIRE(entry.expressions.at(0).name == "笑");
        REQUIRE(entry.expressions.at(2).name == "普通");

        for (std::size_t index = 0; index < term_capacity; ++index) {
            REQUIRE(entry.term_add() != nullptr);
        }

        REQUIRE(entry.term_add() == nullptr);
        entry.terms.clear();
        entry.term_add()->source = "魔贴";
        entry.term_remove(0);
        REQUIRE(entry.terms.empty());

        entry.preset_add()->name = "one";
        entry.preset_add()->name = "two";
        entry.preset_remove(0);
        REQUIRE(entry.presets.at(0).name == "two");
        entry.preset_remove(0);
        entry.preset_remove(0);
        REQUIRE(entry.presets.empty());
    }
}

TEST_CASE("a scene keeps a deduplicated adjacency list", "[data]") {
    SECTION("a duplicate folds, a removal drops and a move reorders") {
        scene node;
        node.add_adjacent(1);
        node.add_adjacent(1);
        REQUIRE(node.adjacent.size() == 1);
        node.add_adjacent(2);
        node.remove_adjacent(1);
        REQUIRE(node.is_adjacent(2));
        REQUIRE_FALSE(node.is_adjacent(1));
        node.adjacent = {1, 2, 3};

        node.move_adjacent(0, 2);

        REQUIRE(node.adjacent == std::vector<int>{2, 3, 1});
    }
}

TEST_CASE("a map keeps its scene links and its spawn", "[data]") {
    SECTION("links and the spawn follow edits and scene removal") {
        map value = two_scene_map();
        value.scene_add_adjacent(0, 1);
        value.scene_add_adjacent(0, 1);
        REQUIRE(value.scenes.at(0).adjacent.size() == 1);
        REQUIRE(value.scenes.at(1).adjacent.size() == 1);
        REQUIRE(value.scene_is_adjacent(1, 0));
        value.scene_remove_adjacent(0, 1);
        REQUIRE(value.scenes.at(0).adjacent.empty());
        REQUIRE(value.scenes.at(1).adjacent.empty());
        value.scene_add_adjacent(0, 0);
        value.scene_add_adjacent(0, 5);
        REQUIRE(value.scenes.at(0).adjacent.empty());

        value = two_scene_map();
        value.scene_add_adjacent(0, 1);
        value.spawn_scene = 1;

        value.scene_remove(0);

        REQUIRE(value.scenes.size() == 1);
        REQUIRE(value.spawn_scene == 0);
        REQUIRE(value.scenes.at(0).adjacent.empty());
        value.scene_remove(7);
        REQUIRE(value.scenes.size() == 1);
        value.scene_remove(0);
        REQUIRE_FALSE(value.spawn_scene.has_value());
    }
}

TEST_CASE("floor_label names the storey it is given", "[data]") {
    REQUIRE(floor_label(0.0F) == "1F");
    REQUIRE(floor_label(floor_height) == "2F");
    REQUIRE(floor_label(9.0F) == "4F");
    REQUIRE(floor_label(-floor_height) == "B1F");
    REQUIRE(floor_label(-9.0F) == "B3F");
    REQUIRE(floor_label(1.5F) == "1.5F");
    REQUIRE(floor_label(-4.5F) == "B1.5F");
}

TEST_CASE("the language tables answer only known languages", "[data]") {
    REQUIRE(tts_code(tts_language::Zh) == std::string_view("zh"));
    REQUIRE(tts_code(tts_language::Ja) == std::string_view("ja"));
    REQUIRE(tts_name(tts_language::Ru) == std::string_view("Russian"));
    REQUIRE_FALSE(tts_name(tts_language::Original).has_value());
}
