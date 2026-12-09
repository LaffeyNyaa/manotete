#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/data/model.h"

namespace {

using manotete::game::data::character;
using manotete::game::data::floor_height;
using manotete::game::data::floor_label;
using manotete::game::data::gender_kind;
using manotete::game::data::map;
using manotete::game::data::max_presets;
using manotete::game::data::preset;
using manotete::game::data::scene;
using manotete::game::data::term;
using manotete::game::data::term_capacity;
using manotete::game::data::tts_code;
using manotete::game::data::tts_language;
using manotete::game::data::tts_name;

map two_scene_map() {
    map value;
    value.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
    value.scene_add("b", 0.0f, 0.0f, 0.0f, 0.0f);
    return value;
}

} // namespace

TEST_CASE("character list operations", "[data]") {
    character character;
    character.expression_add("普通", "a.webp");
    character.expression_add("笑", "b.webp");
    REQUIRE(character.expressions.size() == 2);
    REQUIRE(character.expressions[0].name == "普通");
    REQUIRE(character.expressions[0].sprite == "a.webp");
    REQUIRE(character.expressions[1].name == "笑");
    character.expression_remove(0);
    REQUIRE(character.expressions.size() == 1);
    REQUIRE(character.expressions[0].name == "笑");
    character.expressions = {{"普通", "a.webp"}};
    character.expression_remove(1);
    REQUIRE(character.expressions.size() == 1);

    character.expressions = {
        {"普通", "a.webp"}, {"笑", "b.webp"}, {"哭", "c.webp"}};

    character.expression_move(0, 2);
    REQUIRE(character.expressions[0].name == "笑");
    REQUIRE(character.expressions[1].name == "哭");
    REQUIRE(character.expressions[2].name == "普通");
    character.expressions = {{"普通", "a.webp"}, {"笑", "b.webp"}};
    character.expression_move(0, 0);
    character.expression_move(0, 2);
    REQUIRE(character.expressions.size() == 2);
    REQUIRE(character.expressions[0].name == "普通");

    term *added = character.term_add();
    REQUIRE(added != nullptr);
    added->source = "魔贴";
    added->target = "Manotete";
    REQUIRE(character.terms.size() == 1);
    REQUIRE(character.terms[0].source == "魔贴");
    character.terms.clear();

    for (std::size_t index = 0; index < term_capacity; ++index) {
        REQUIRE(character.term_add() != nullptr);
    }

    REQUIRE(character.term_add() == nullptr);
    REQUIRE(character.terms.size() == term_capacity);
    character.terms.clear();
    character.term_add()->source = "a";
    character.term_remove(0);
    REQUIRE(character.terms.empty());
    character.term_remove(0);

    preset *added_preset = character.preset_add();
    REQUIRE(added_preset != nullptr);
    added_preset->name = "Greeting";
    added_preset->text = "Hello there.";
    const std::string voice = "characters/Miko/presets/greeting.mp3";
    added_preset->voice = voice;
    REQUIRE(character.presets.size() == 1);
    REQUIRE(character.presets[0].name == "Greeting");
    REQUIRE(character.presets[0].text == "Hello there.");
    REQUIRE(character.presets[0].voice == voice);
    character.presets.clear();

    for (std::size_t index = 0; index < max_presets; ++index) {
        REQUIRE(character.preset_add() != nullptr);
    }

    REQUIRE(character.preset_add() == nullptr);
    REQUIRE(character.presets.size() == max_presets);
    character.presets.clear();
    character.preset_add()->name = "one";
    character.preset_add()->name = "two";
    character.preset_remove(0);
    REQUIRE(character.presets.size() == 1);
    REQUIRE(character.presets[0].name == "two");
    character.preset_remove(0);
    character.preset_remove(0);
    REQUIRE(character.presets.empty());
}

TEST_CASE("map and scene operations", "[data]") {
    scene scene;
    scene.add_adjacent(1);
    scene.add_adjacent(1);
    REQUIRE(scene.adjacent.size() == 1);
    REQUIRE(scene.is_adjacent(1));
    REQUIRE_FALSE(scene.is_adjacent(2));
    scene.add_adjacent(2);
    scene.add_adjacent(1);
    scene.remove_adjacent(1);
    REQUIRE(scene.adjacent.size() == 1);
    REQUIRE_FALSE(scene.is_adjacent(1));
    REQUIRE(scene.is_adjacent(2));
    scene.adjacent = {1, 2, 3};
    scene.move_adjacent(0, 2);
    REQUIRE(scene.adjacent[0] == 2);
    REQUIRE(scene.adjacent[1] == 3);
    REQUIRE(scene.adjacent[2] == 1);
    scene.adjacent = {1};
    scene.move_adjacent(1, 0);
    scene.move_adjacent(0, 0);
    REQUIRE(scene.adjacent.size() == 1);
    REQUIRE(scene.adjacent[0] == 1);

    map link_map = two_scene_map();
    link_map.scene_add_adjacent(0, 1);
    link_map.scene_add_adjacent(0, 1);
    REQUIRE(link_map.scenes[0].adjacent.size() == 1);
    REQUIRE(link_map.scenes[1].adjacent.size() == 1);
    REQUIRE(link_map.scene_is_adjacent(0, 1));
    REQUIRE(link_map.scene_is_adjacent(1, 0));
    link_map = two_scene_map();
    link_map.scene_add_adjacent(0, 0);
    link_map.scene_add_adjacent(0, 2);
    link_map.scene_add_adjacent(5, 1);
    REQUIRE(link_map.scenes[0].adjacent.empty());
    REQUIRE(link_map.scenes[1].adjacent.empty());
    REQUIRE_FALSE(link_map.scene_is_adjacent(2, 0));
    link_map = two_scene_map();
    link_map.scene_add_adjacent(0, 1);
    link_map.scene_remove_adjacent(0, 1);
    REQUIRE(link_map.scenes[0].adjacent.empty());
    REQUIRE(link_map.scenes[1].adjacent.empty());
    link_map.scene_add_adjacent(0, 1);
    link_map.scene_remove_adjacent(0, 5);
    REQUIRE(link_map.scene_is_adjacent(0, 1));
    REQUIRE(link_map.scene_is_adjacent(1, 0));
    link_map.scene_remove_adjacent(5, 0);
    REQUIRE(link_map.scene_is_adjacent(0, 1));
    REQUIRE(link_map.scene_is_adjacent(1, 0));
    link_map.scene_move_adjacent(0, 0, 0);
    REQUIRE(link_map.scene_is_adjacent(0, 1));
    link_map.scene_move_adjacent(5, 0, 0);
    REQUIRE(link_map.scene_is_adjacent(0, 1));

    map scene_map;
    REQUIRE(scene_map.scene_add("a", 1.0f, 2.0f, 3.0f, 0.5f) == 0);
    REQUIRE(scene_map.scene_add("b", 4.0f, 5.0f, 6.0f, 1.0f) == 1);
    REQUIRE(scene_map.scenes[1].position[0] == 4.0f);
    REQUIRE(scene_map.scenes[1].yaw == 1.0f);
    scene_map.spawn_scene = 2;
    scene_map.scene_add("c", 0.0f, 0.0f, 0.0f, 0.0f);
    scene_map.scene_add_adjacent(0, 1);
    scene_map.scene_add_adjacent(1, 2);
    scene_map.scene_remove(1);
    REQUIRE(scene_map.scenes.size() == 2);
    REQUIRE(scene_map.scenes[0].adjacent.empty());
    REQUIRE(scene_map.scenes[1].adjacent.empty());
    REQUIRE_FALSE(scene_map.scene_is_adjacent(0, 1));
    REQUIRE(scene_map.spawn_scene == 1);
    scene_map.scene_remove(1);
    REQUIRE(scene_map.spawn_scene == 0);
    scene_map.scene_remove(0);
    REQUIRE(scene_map.spawn_scene == -1);
    scene_map = two_scene_map();
    scene_map.spawn_scene = 1;
    scene_map.scene_remove(0);
    REQUIRE(scene_map.spawn_scene == 0);
    scene_map.scene_remove(1);
    REQUIRE(scene_map.scenes.size() == 1);
}

TEST_CASE("floor labels and storeys", "[data]") {
    for (const auto &[height, label] : {std::pair{0.0f, "1F"},
                                        {floor_height, "2F"},
                                        {6.0f, "3F"},
                                        {-floor_height, "B1F"},
                                        {-2.0f * floor_height, "B2F"},
                                        {1.5f, "1.5F"},
                                        {-4.5f, "B1.5F"}}) {
        REQUIRE(floor_label(height) == label);
    }

    map empty;
    REQUIRE(empty.floors().empty());

    map map;
    map.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
    map.scene_add("b", 0.0f, 3.0f, 0.0f, 0.0f);
    map.scene_add("c", 0.0f, -3.0f, 0.0f, 0.0f);
    map.scene_add("d", 0.0f, 3.4f, 0.0f, 0.0f);
    REQUIRE(map.floors() == std::vector<float>{-3.0f, 0.0f, 3.0f});
}

TEST_CASE("tts language tables and defaults", "[data]") {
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
    REQUIRE(tts_code(static_cast<tts_language>(99)) == nullptr);
    REQUIRE(tts_name(static_cast<tts_language>(99)) == nullptr);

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
