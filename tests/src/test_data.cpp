#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mano/game/data/model.h"

namespace {

using mano::game::data::character;
using mano::game::data::expression;
using mano::game::data::floor_height;
using mano::game::data::floor_label;
using mano::game::data::gender_kind;
using mano::game::data::map;
using mano::game::data::max_presets;
using mano::game::data::preset;
using mano::game::data::scene;
using mano::game::data::term;
using mano::game::data::term_capacity;
using mano::game::data::tts_code;
using mano::game::data::tts_language;
using mano::game::data::tts_name;

} // namespace

TEST_CASE("character expression list operations", "[data]") {
    character character;

    SECTION("add appends and returns the new expression") {
        character.expression_add("普通", "a.webp");
        character.expression_add("笑", "b.webp");
        REQUIRE(character.expressions.size() == 2);
        REQUIRE(character.expressions[0].name == "普通");
        REQUIRE(character.expressions[0].sprite == "a.webp");
        REQUIRE(character.expressions[1].name == "笑");
    }

    SECTION("remove erases the indexed expression") {
        character.expression_add("普通", "a.webp");
        character.expression_add("笑", "b.webp");
        character.expression_remove(0);
        REQUIRE(character.expressions.size() == 1);
        REQUIRE(character.expressions[0].name == "笑");
    }

    SECTION("remove ignores out of range index") {
        character.expression_add("普通", "a.webp");
        character.expression_remove(1);
        REQUIRE(character.expressions.size() == 1);
    }

    SECTION("move reorders expressions") {
        character.expression_add("普通", "a.webp");
        character.expression_add("笑", "b.webp");
        character.expression_add("哭", "c.webp");
        character.expression_move(0, 2);
        REQUIRE(character.expressions[0].name == "笑");
        REQUIRE(character.expressions[1].name == "哭");
        REQUIRE(character.expressions[2].name == "普通");
    }

    SECTION("move ignores equal or out of range indices") {
        character.expression_add("普通", "a.webp");
        character.expression_add("笑", "b.webp");
        character.expression_move(0, 0);
        character.expression_move(0, 2);
        REQUIRE(character.expressions.size() == 2);
        REQUIRE(character.expressions[0].name == "普通");
    }
}

TEST_CASE("character term list is bounded", "[data]") {
    character character;

    SECTION("add appends empty terms") {
        term *added = character.term_add();
        REQUIRE(added != nullptr);
        added->source = "魔贴";
        added->target = "Manotete";
        REQUIRE(character.terms.size() == 1);
        REQUIRE(character.terms[0].source == "魔贴");
    }

    SECTION("add fails once the capacity is reached") {
        for (std::size_t index = 0; index < term_capacity; ++index) {
            REQUIRE(character.term_add() != nullptr);
        }

        REQUIRE(character.term_add() == nullptr);
        REQUIRE(character.terms.size() == term_capacity);
    }

    SECTION("remove erases the indexed term") {
        term *added = character.term_add();
        added->source = "a";
        character.term_remove(0);
        REQUIRE(character.terms.empty());
        character.term_remove(0);
    }
}

TEST_CASE("character preset list is bounded", "[data]") {
    character character;

    SECTION("add appends empty presets") {
        preset *added = character.preset_add();
        REQUIRE(added != nullptr);
        added->name = "Greeting";
        added->text = "Hello there.";
        added->voice = "characters/Miko/presets/greeting.mp3";
        REQUIRE(character.presets.size() == 1);
        REQUIRE(character.presets[0].name == "Greeting");
        REQUIRE(character.presets[0].text == "Hello there.");

        REQUIRE(character.presets[0].voice ==
                "characters/Miko/presets/greeting.mp3");
    }

    SECTION("add fails once the capacity is reached") {
        for (std::size_t index = 0; index < max_presets; ++index) {
            REQUIRE(character.preset_add() != nullptr);
        }

        REQUIRE(character.preset_add() == nullptr);
        REQUIRE(character.presets.size() == max_presets);
    }

    SECTION("remove erases the indexed preset") {
        character.preset_add()->name = "one";
        character.preset_add()->name = "two";
        character.preset_remove(0);
        REQUIRE(character.presets.size() == 1);
        REQUIRE(character.presets[0].name == "two");
        character.preset_remove(0);
        character.preset_remove(0);
        REQUIRE(character.presets.empty());
    }
}

TEST_CASE("scene adjacency operations", "[data]") {
    scene scene;

    SECTION("add is idempotent") {
        scene.add_adjacent(1);
        scene.add_adjacent(1);
        REQUIRE(scene.adjacent.size() == 1);
        REQUIRE(scene.is_adjacent(1));
        REQUIRE_FALSE(scene.is_adjacent(2));
    }

    SECTION("remove erases only the matching entries") {
        scene.add_adjacent(1);
        scene.add_adjacent(2);
        scene.add_adjacent(1);
        scene.remove_adjacent(1);
        REQUIRE(scene.adjacent.size() == 1);
        REQUIRE_FALSE(scene.is_adjacent(1));
        REQUIRE(scene.is_adjacent(2));
    }

    SECTION("move reorders the adjacency list") {
        scene.add_adjacent(1);
        scene.add_adjacent(2);
        scene.add_adjacent(3);
        scene.move_adjacent(0, 2);
        REQUIRE(scene.adjacent[0] == 2);
        REQUIRE(scene.adjacent[1] == 3);
        REQUIRE(scene.adjacent[2] == 1);
    }

    SECTION("move ignores equal or out of range indices") {
        scene.add_adjacent(1);
        scene.move_adjacent(1, 0);
        scene.move_adjacent(0, 0);
        REQUIRE(scene.adjacent.size() == 1);
        REQUIRE(scene.adjacent[0] == 1);
    }
}

TEST_CASE("bidirectional scene adjacency helpers", "[data]") {
    map map;
    map.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
    map.scene_add("b", 0.0f, 0.0f, 0.0f, 0.0f);

    SECTION("linking is mutual and idempotent") {
        map.scene_add_adjacent(0, 1);
        map.scene_add_adjacent(0, 1);
        REQUIRE(map.scenes[0].adjacent.size() == 1);
        REQUIRE(map.scenes[1].adjacent.size() == 1);
        REQUIRE(map.scene_is_adjacent(0, 1));
        REQUIRE(map.scene_is_adjacent(1, 0));
    }

    SECTION("self links and out of range indices are ignored") {
        map.scene_add_adjacent(0, 0);
        map.scene_add_adjacent(0, 2);
        map.scene_add_adjacent(5, 1);
        REQUIRE(map.scenes[0].adjacent.empty());
        REQUIRE(map.scenes[1].adjacent.empty());
        REQUIRE_FALSE(map.scene_is_adjacent(2, 0));
    }

    SECTION("unlinking is mutual") {
        map.scene_add_adjacent(0, 1);
        map.scene_remove_adjacent(0, 1);
        REQUIRE(map.scenes[0].adjacent.empty());
        REQUIRE(map.scenes[1].adjacent.empty());
    }

    SECTION("unlinking with an out of range index changes nothing") {
        map.scene_add_adjacent(0, 1);
        map.scene_remove_adjacent(0, 5);
        REQUIRE(map.scene_is_adjacent(0, 1));
        REQUIRE(map.scene_is_adjacent(1, 0));
        map.scene_remove_adjacent(5, 0);
        REQUIRE(map.scene_is_adjacent(0, 1));
        REQUIRE(map.scene_is_adjacent(1, 0));
    }

    SECTION("move only touches the given scene") {
        map.scene_add_adjacent(0, 1);
        map.scene_move_adjacent(0, 0, 0);
        REQUIRE(map.scene_is_adjacent(0, 1));
        map.scene_move_adjacent(5, 0, 0);
        REQUIRE(map.scene_is_adjacent(0, 1));
    }
}

TEST_CASE("map scene operations", "[data]") {
    SECTION("scene_add appends and returns the index") {
        map map;
        REQUIRE(map.scene_add("a", 1.0f, 2.0f, 3.0f, 0.5f) == 0);
        REQUIRE(map.scene_add("b", 4.0f, 5.0f, 6.0f, 1.0f) == 1);
        REQUIRE(map.scenes[1].position[0] == 4.0f);
        REQUIRE(map.scenes[1].yaw == 1.0f);
    }

    SECTION("scene_remove reindexes adjacency lists and spawn scene") {
        map map;
        map.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
        map.scene_add("b", 0.0f, 0.0f, 0.0f, 0.0f);
        map.scene_add("c", 0.0f, 0.0f, 0.0f, 0.0f);
        map.scene_add_adjacent(0, 1);
        map.scene_add_adjacent(1, 2);
        map.spawn_scene = 2;

        map.scene_remove(1);
        REQUIRE(map.scenes.size() == 2);
        REQUIRE(map.scenes[0].adjacent.empty());
        REQUIRE(map.scenes[1].adjacent.empty());
        REQUIRE_FALSE(map.scene_is_adjacent(0, 1));
        REQUIRE(map.spawn_scene == 1);
    }

    SECTION("spawn scene falls back when its scene is removed") {
        map map;
        map.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
        map.scene_add("b", 0.0f, 0.0f, 0.0f, 0.0f);
        map.spawn_scene = 1;
        map.scene_remove(1);
        REQUIRE(map.spawn_scene == 0);

        map.scene_remove(0);
        REQUIRE(map.spawn_scene == -1);
    }

    SECTION("spawn scene shifts down when an earlier scene is removed") {
        map map;
        map.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
        map.scene_add("b", 0.0f, 0.0f, 0.0f, 0.0f);
        map.spawn_scene = 1;
        map.scene_remove(0);
        REQUIRE(map.spawn_scene == 0);
    }

    SECTION("scene_remove ignores out of range index") {
        map map;
        map.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
        map.scene_remove(1);
        REQUIRE(map.scenes.size() == 1);
    }
}

TEST_CASE("floor_label formats storey names", "[data]") {
    REQUIRE(floor_label(0.0f) == "1F");
    REQUIRE(floor_label(floor_height) == "2F");
    REQUIRE(floor_label(6.0f) == "3F");
    REQUIRE(floor_label(-floor_height) == "B1F");
    REQUIRE(floor_label(-2.0f * floor_height) == "B2F");
    REQUIRE(floor_label(1.5f) == "1.5F");
    REQUIRE(floor_label(-4.5f) == "B1.5F");
}

TEST_CASE("map floors collects distinct storeys in order", "[data]") {
    SECTION("empty map has no floors") {
        map map;
        REQUIRE(map.floors().empty());
    }

    SECTION("floors are deduplicated and sorted") {
        map map;
        map.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
        map.scene_add("b", 0.0f, 3.0f, 0.0f, 0.0f);
        map.scene_add("c", 0.0f, -3.0f, 0.0f, 0.0f);
        map.scene_add("d", 0.0f, 3.4f, 0.0f, 0.0f);
        const std::vector<float> floors = map.floors();
        REQUIRE(floors.size() == 3);
        REQUIRE(floors[0] == -3.0f);
        REQUIRE(floors[1] == 0.0f);
        REQUIRE(floors[2] == 3.0f);
    }
}

TEST_CASE("tts language tables expose every language", "[data]") {
    SECTION("codes and names align with the enumeration") {
        REQUIRE(std::string(tts_code(tts_language::Original)) == "");
        REQUIRE(std::string(tts_code(tts_language::Zh)) == "zh");
        REQUIRE(std::string(tts_code(tts_language::En)) == "en");
        REQUIRE(std::string(tts_code(tts_language::De)) == "de");
        REQUIRE(std::string(tts_code(tts_language::It)) == "it");
        REQUIRE(std::string(tts_code(tts_language::Pt)) == "pt");
        REQUIRE(std::string(tts_code(tts_language::Es)) == "es");
        REQUIRE(std::string(tts_code(tts_language::Ja)) == "ja");
        REQUIRE(std::string(tts_code(tts_language::Ko)) == "ko");
        REQUIRE(std::string(tts_code(tts_language::Fr)) == "fr");
        REQUIRE(std::string(tts_code(tts_language::Ru)) == "ru");

        REQUIRE(std::string(tts_name(tts_language::Zh)) == "Chinese");
        REQUIRE(std::string(tts_name(tts_language::En)) == "English");
        REQUIRE(std::string(tts_name(tts_language::Ru)) == "Russian");
    }

    SECTION("out of range values yield null") {
        REQUIRE(tts_code(static_cast<tts_language>(99)) == nullptr);
        REQUIRE(tts_name(static_cast<tts_language>(99)) == nullptr);
    }
}

TEST_CASE("default data model values", "[data]") {
    character character;
    REQUIRE(character.gender == gender_kind::Female);
    REQUIRE(character.speech_language == tts_language::Original);
    REQUIRE(character.color == std::array<std::uint8_t, 3>{0, 0, 0});

    scene scene;
    REQUIRE(scene.position == std::array<float, 3>{0.0f, 0.0f, 0.0f});
    REQUIRE(scene.yaw == 0.0f);

    map map;
    REQUIRE(map.spawn_scene == 0);
}
