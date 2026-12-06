#include "mano/game/data/model.h"

#include "mano/game/data/storage.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"

#include "mano/tests/test_temp_dir.h"

namespace {

using mano::game::data::character;
using mano::game::data::expression;
using mano::game::data::gender_kind;
using mano::game::data::load_characters;
using mano::game::data::load_maps;
using mano::game::data::map;
using mano::game::data::scene;
using mano::game::data::store;
using mano::game::data::tts_language;

std::string localized(std::string_view key) {
    return std::string(mano::engine::i18n::tr(key));
}

void write_file(const std::string &path, const std::string &text) {
    std::ofstream stream(path, std::ios::binary);
    stream << text;
}

} // namespace

TEST_CASE("store starts empty and creates characters", "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    {
        store user_store(user_dir);
        REQUIRE(user_store.characters().empty());
        REQUIRE(user_store.maps().empty());

        character &created = user_store.character_create();
        REQUIRE(created.id == localized(mano::engine::i18n::key::characterNew));
        REQUIRE(created.name == created.id);
        REQUIRE(created.gender == gender_kind::Other);
        REQUIRE(created.humanoid);
        REQUIRE(created.speech_language == tts_language::Original);

        REQUIRE(mano::engine::platform::file::exists(
            user_store.character_dir(created) + "/character.json"));
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("character roundtrips through the user directory", "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    {
        store user_store(user_dir);
        character &created = user_store.character_create();
        created.name = "雪乃";
        created.color = {140, 160, 255};
        created.gender = gender_kind::Female;
        created.humanoid = false;
        created.speech_language = tts_language::Ja;
        created.voice = "voices/yukino.mp3";
        created.fish_audio_voice = "external-fish-voice-id";

        created.persona =
            "你是雪乃，\n性格冷淡，说话简短。\nAlways stay in character.";

        created.expression_add("普通", "sprites/normal.webp");
        created.expression_add("笑", "sprites/smile.webp");
        mano::game::data::term *term = created.term_add();
        term->source = "魔贴";
        term->target = "Manotete";

        mano::game::data::preset *greeting = created.preset_add();
        REQUIRE(greeting != nullptr);
        greeting->name = "打招呼";
        greeting->text = "你好，今天天气不错。";
        greeting->voice = "characters/雪乃/presets/greeting.mp3";
        mano::game::data::preset *farewell = created.preset_add();
        REQUIRE(farewell != nullptr);
        farewell->name = "告别";
        farewell->text = "再见。";

        user_store.character_save(created);
    }

    {
        store user_store(user_dir);
        REQUIRE(user_store.characters().size() == 1);
        const character &loaded = user_store.characters()[0];
        REQUIRE(loaded.id == "雪乃");
        REQUIRE(loaded.name == "雪乃");

        REQUIRE(mano::engine::platform::file::exists(
            user_store.path("characters/雪乃/character.json")));

        REQUIRE_FALSE(mano::engine::platform::file::exists(user_store.path(
            "characters/" + localized(mano::engine::i18n::key::characterNew))));

        REQUIRE(loaded.color == std::array<std::uint8_t, 3>{140, 160, 255});
        REQUIRE(loaded.gender == gender_kind::Female);
        REQUIRE_FALSE(loaded.humanoid);
        REQUIRE(loaded.speech_language == tts_language::Ja);
        REQUIRE(loaded.voice == "voices/yukino.mp3");
        REQUIRE(loaded.fish_audio_voice == "external-fish-voice-id");

        REQUIRE(loaded.persona ==
                "你是雪乃，\n性格冷淡，说话简短。\nAlways stay in character.");

        REQUIRE(loaded.expressions.size() == 2);
        REQUIRE(loaded.expressions[0].name == "普通");
        REQUIRE(loaded.expressions[0].sprite == "sprites/normal.webp");
        REQUIRE(loaded.expressions[1].sprite == "sprites/smile.webp");
        REQUIRE(loaded.terms.size() == 1);
        REQUIRE(loaded.terms[0].source == "魔贴");
        REQUIRE(loaded.terms[0].target == "Manotete");

        REQUIRE(loaded.presets.size() == 2);
        REQUIRE(loaded.presets[0].name == "打招呼");
        REQUIRE(loaded.presets[0].text == "你好，今天天气不错。");

        REQUIRE(loaded.presets[0].voice ==
                "characters/雪乃/presets/greeting.mp3");

        REQUIRE(loaded.presets[1].name == "告别");
        REQUIRE(loaded.presets[1].text == "再见。");
        REQUIRE(loaded.presets[1].voice.empty());
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("character deletion removes the stored directory", "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    {
        store user_store(user_dir);
        character &created = user_store.character_create();
        const std::string directory = user_store.character_dir(created);
        REQUIRE(user_store.character_delete(0));
        REQUIRE_FALSE(mano::engine::platform::file::exists(directory));
        REQUIRE_FALSE(user_store.character_delete(0));
    }

    {
        store user_store(user_dir);
        REQUIRE(user_store.characters().empty());
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("load_characters parses stored json", "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    const std::string character_dir =
        mano::engine::platform::file::join(user_dir, "characters/c_1");

    mano::engine::platform::file::make_dir(character_dir);

    write_file(
        mano::engine::platform::file::join(character_dir, "character.json"),
        R"({
                    "id": "c_1",
                    "name": "雪乃",
                    "color": [300, -20, 100],
                    "gender": 5,
                    "tts_language": 99,
                    "voice": "a.mp3",
                    "expressions": [
                        {"name": "普通", "sprite": "a.webp"},
                        {"name": "坏行"},
                        "not an object"
                    ],
                    "terms": [
                        {"source": "s", "target": "t"}
                    ],
                    "presets": [
                        {"name": "  Greeting  ", "text": "hello",
                         "voice": "characters/c_1/presets/greeting.mp3"},
                        {"name": "   ", "text": "blank name"},
                        {"name": "NoSpeech", "text": "   "},
                        {"name": "NoText"},
                        {"name": "Extra", "text": "kept", "voice": 4},
                        "not an object"
                    ]
                })");

    store user_store(user_dir);
    REQUIRE(user_store.characters().size() == 1);
    const character &loaded = user_store.characters()[0];
    REQUIRE(loaded.id == "雪乃");
    REQUIRE(loaded.name == "雪乃");

    REQUIRE(mano::engine::platform::file::exists(
        user_store.path("characters/雪乃/character.json")));

    REQUIRE_FALSE(mano::engine::platform::file::exists(
        user_store.path("characters/c_1")));

    REQUIRE(loaded.color == std::array<std::uint8_t, 3>{255, 0, 100});
    REQUIRE(loaded.gender == gender_kind::Other);
    REQUIRE(loaded.humanoid);
    REQUIRE(loaded.speech_language == tts_language::Ru);
    REQUIRE(loaded.voice == "a.mp3");
    REQUIRE(loaded.persona.empty());
    REQUIRE(loaded.expressions.size() == 1);
    REQUIRE(loaded.expressions[0].name == "普通");
    REQUIRE(loaded.terms.size() == 1);
    REQUIRE(loaded.terms[0].source == "s");

    REQUIRE(loaded.presets.size() == 2);
    REQUIRE(loaded.presets[0].name == "Greeting");
    REQUIRE(loaded.presets[0].text == "hello");

    REQUIRE(loaded.presets[0].voice == "characters/雪乃/presets/greeting.mp3");

    REQUIRE(loaded.presets[1].name == "Extra");
    REQUIRE(loaded.presets[1].text == "kept");
    REQUIRE(loaded.presets[1].voice.empty());

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("load_characters caps the preset list", "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    const std::string character_dir =
        mano::engine::platform::file::join(user_dir, "characters/c_1");

    mano::engine::platform::file::make_dir(character_dir);

    std::string presets;

    for (std::size_t index = 0; index < mano::game::data::max_presets + 4;
         ++index) {
        if (!presets.empty()) {
            presets += ",";
        }

        presets += "{\"name\": \"p" + std::to_string(index) +
                   "\", \"text\": \"line\"}";
    }

    write_file(
        mano::engine::platform::file::join(character_dir, "character.json"),
        "{\"id\": \"c_1\", \"name\": \"Yuki\", \"presets\": [" + presets +
            "]}");

    store user_store(user_dir);
    REQUIRE(user_store.characters().size() == 1);

    REQUIRE(user_store.characters()[0].presets.size() ==
            mano::game::data::max_presets);

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("loaders skip directories without their json", "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    mano::engine::platform::file::make_dir(
        mano::engine::platform::file::join(user_dir, "characters/empty_dir"));

    mano::engine::platform::file::make_dir(
        mano::engine::platform::file::join(user_dir, "maps/d"));

    store user_store(user_dir);
    REQUIRE(user_store.characters().empty());
    REQUIRE(user_store.maps().empty());
    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("load_maps parses scenes and adjacency", "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    const std::string map_dir =
        mano::engine::platform::file::join(user_dir, "maps/m_1");

    mano::engine::platform::file::make_dir(map_dir);

    write_file(mano::engine::platform::file::join(map_dir, "map.json"),
               R"({
                    "id": "m_1",
                    "name": "校园",
                    "spawn_scene": 9,
                    "scenes": [
                        {
                            "name": "教室",
                            "image": "classroom.webp",
                            "position": [1.5, 3.0, 2.5],
                            "yaw": 90.0,
                            "adjacent": [1, 1, 0, 5]
                        },
                        {
                            "name": "走廊",
                            "adjacent": [0]
                        }
                    ]
                })");

    store user_store(user_dir);
    REQUIRE(user_store.maps().size() == 1);
    const map &loaded = user_store.maps()[0];
    REQUIRE(loaded.id == "校园");
    REQUIRE(loaded.name == "校园");

    REQUIRE(mano::engine::platform::file::exists(
        user_store.path("maps/校园/map.json")));

    REQUIRE_FALSE(
        mano::engine::platform::file::exists(user_store.path("maps/m_1")));

    REQUIRE(loaded.spawn_scene == 1);
    REQUIRE(loaded.scenes.size() == 2);

    const scene &classroom = loaded.scenes[0];
    REQUIRE(classroom.name == "教室");
    REQUIRE(classroom.image == "classroom.webp");
    REQUIRE(classroom.position[0] == 1.5f);
    REQUIRE(classroom.position[1] == 3.0f);
    REQUIRE(classroom.position[2] == 2.5f);
    REQUIRE(classroom.yaw == 90.0f);
    REQUIRE(classroom.adjacent == std::vector<int>{1});
    REQUIRE_FALSE(loaded.scene_is_adjacent(0, 0));

    const scene &corridor = loaded.scenes[1];
    REQUIRE(corridor.name == "走廊");
    REQUIRE(corridor.image.empty());
    REQUIRE(corridor.adjacent == std::vector<int>{0});
    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("load_maps keeps an unset spawn scene when scenes exist",
          "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    const std::string map_dir =
        mano::engine::platform::file::join(user_dir, "maps/m_1");

    mano::engine::platform::file::make_dir(map_dir);

    write_file(mano::engine::platform::file::join(map_dir, "map.json"),
               R"({"id": "m_1", "scenes": [{"name": "教室"}]})");

    store user_store(user_dir);
    REQUIRE(user_store.maps().size() == 1);

    const std::string fallback = localized(mano::engine::i18n::key::mapNew);

    REQUIRE(user_store.maps()[0].id == fallback);
    REQUIRE(user_store.maps()[0].name == fallback);
    REQUIRE(user_store.maps()[0].spawn_scene == 0);

    REQUIRE(mano::engine::platform::file::exists(
        user_store.path("maps/" + fallback + "/map.json")));

    REQUIRE_FALSE(
        mano::engine::platform::file::exists(user_store.path("maps/m_1")));

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("map background persists through a save and reload", "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    const std::string written =
        "世界的故事\n\nThe bots hear this text.\n最后一行";

    {
        store user_store(user_dir);
        map &created = user_store.map_create();
        created.background = written;
        REQUIRE(user_store.map_save(created));

        std::ifstream stored(
            user_store.path("maps/" + created.id + "/map.json"),
            std::ios::binary);

        std::ostringstream json;
        json << stored.rdbuf();

        REQUIRE(json.str().find("\"background\"") != std::string::npos);
    }

    {
        store user_store(user_dir);
        REQUIRE(user_store.maps().size() == 1);
        REQUIRE(user_store.maps()[0].background == written);
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("load_maps keeps an absent background empty", "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    const std::string map_dir =
        mano::engine::platform::file::join(user_dir, "maps/m_1");

    mano::engine::platform::file::make_dir(map_dir);

    write_file(mano::engine::platform::file::join(map_dir, "map.json"),
               R"({"id": "m_1", "name": "旧地图"})");

    store user_store(user_dir);
    REQUIRE(user_store.maps().size() == 1);

    const map &loaded = user_store.maps()[0];
    REQUIRE(loaded.id == "旧地图");
    REQUIRE(loaded.name == "旧地图");
    REQUIRE(loaded.background.empty());

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("expression_delete drops the sprite file once unreferenced",
          "[data_io]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    store user_store(user_dir);
    character &created = user_store.character_create();
    created.expression_add("笑", "sprites/smile.webp");
    created.expression_add("大笑", "sprites/smile.webp");
    mano::engine::platform::file::make_dir(user_store.path("sprites"));
    write_file(user_store.path("sprites/smile.webp"), "sprite");

    SECTION("the sprite stays while other expressions reference it") {
        REQUIRE(mano::game::data::expression_delete(user_store, created, 0));
        REQUIRE(created.expressions.size() == 1);

        REQUIRE(mano::engine::platform::file::exists(
            user_store.path("sprites/smile.webp")));
    }

    SECTION("the sprite is removed with the last reference") {
        REQUIRE(mano::game::data::expression_delete(user_store, created, 0));
        REQUIRE(mano::game::data::expression_delete(user_store, created, 0));
        REQUIRE(created.expressions.empty());

        REQUIRE_FALSE(mano::engine::platform::file::exists(
            user_store.path("sprites/smile.webp")));
    }

    SECTION("out of range index fails") {
        REQUIRE_FALSE(
            mano::game::data::expression_delete(user_store, created, 2));
    }

    mano::tests::remove_temp_dir(user_dir);
}
