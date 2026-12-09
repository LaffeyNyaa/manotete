#include <cstddef>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/storage.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

namespace file = manotete::engine::platform::file;
namespace i18n_keys = manotete::engine::i18n::key;

using manotete::game::data::character;
using manotete::game::data::expression_delete;
using manotete::game::data::gender_kind;
using manotete::game::data::map;
using manotete::game::data::max_presets;
using manotete::game::data::preset;
using manotete::game::data::scene;
using manotete::game::data::store;
using manotete::game::data::term;
using manotete::game::data::tts_language;
using manotete::tests::localized;
using manotete::tests::write_file;

const std::string persona_text =
    "你是雪乃，\n性格冷淡，说话简短。\nAlways stay in character.";

const std::string greeting_voice = "characters/雪乃/presets/greeting.mp3";

const std::string greeting_text = "你好，今天天气不错。";

} // namespace

TEST_CASE("store creates and deletes characters", "[data_io]") {
    const manotete::tests::temp_dir temp;
    const std::string &user_dir = temp.path();
    store user_store(user_dir);
    REQUIRE(user_store.characters().empty());
    REQUIRE(user_store.maps().empty());
    character &created = user_store.character_create();
    REQUIRE(created.id == localized(i18n_keys::characterNew));
    REQUIRE(created.name == created.id);
    REQUIRE(created.gender == gender_kind::Other);
    REQUIRE(created.humanoid);
    REQUIRE(created.speech_language == tts_language::Original);
    const std::string directory = user_store.character_dir(created);
    REQUIRE(file::exists(directory + "/character.json"));
    REQUIRE(user_store.character_delete(0));
    REQUIRE_FALSE(file::exists(directory));
    REQUIRE_FALSE(user_store.character_delete(0));
    store reopened(user_dir);
    REQUIRE(reopened.characters().empty());
}

TEST_CASE("character roundtrips through the user directory", "[data_io]") {
    const manotete::tests::temp_dir temp;
    const std::string &user_dir = temp.path();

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
        created.persona = persona_text;
        created.expression_add("普通", "sprites/normal.webp");
        created.expression_add("笑", "sprites/smile.webp");
        term *added_term = created.term_add();
        added_term->source = "魔贴";
        added_term->target = "Manotete";
        preset *greeting = created.preset_add();
        REQUIRE(greeting != nullptr);
        greeting->name = "打招呼";
        greeting->text = greeting_text;
        greeting->voice = greeting_voice;
        preset *farewell = created.preset_add();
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

        REQUIRE(
            file::exists(user_store.path("characters/雪乃/character.json")));

        REQUIRE_FALSE(file::exists(user_store.path(
            "characters/" + localized(i18n_keys::characterNew))));

        REQUIRE(loaded.color == std::array<std::uint8_t, 3>{140, 160, 255});
        REQUIRE(loaded.gender == gender_kind::Female);
        REQUIRE_FALSE(loaded.humanoid);
        REQUIRE(loaded.speech_language == tts_language::Ja);
        REQUIRE(loaded.voice == "voices/yukino.mp3");
        REQUIRE(loaded.fish_audio_voice == "external-fish-voice-id");
        REQUIRE(loaded.persona == persona_text);
        REQUIRE(loaded.expressions.size() == 2);
        REQUIRE(loaded.expressions[0].name == "普通");
        REQUIRE(loaded.expressions[0].sprite == "sprites/normal.webp");
        REQUIRE(loaded.expressions[1].sprite == "sprites/smile.webp");
        REQUIRE(loaded.terms.size() == 1);
        REQUIRE(loaded.terms[0].source == "魔贴");
        REQUIRE(loaded.terms[0].target == "Manotete");
        REQUIRE(loaded.presets.size() == 2);
        REQUIRE(loaded.presets[0].name == "打招呼");
        REQUIRE(loaded.presets[0].text == greeting_text);
        REQUIRE(loaded.presets[0].voice == greeting_voice);
        REQUIRE(loaded.presets[1].name == "告别");
        REQUIRE(loaded.presets[1].text == "再见。");
        REQUIRE(loaded.presets[1].voice.empty());
    }
}

TEST_CASE("load_characters parses stored json", "[data_io]") {
    const manotete::tests::temp_dir temp;
    const std::string &user_dir = temp.path();
    const std::string character_dir = file::join(user_dir, "characters/c_1");
    file::make_dir(character_dir);

    write_file(file::join(character_dir, "character.json"),
               R"({"id":"c_1","name":"雪乃","color":[300,-20,100],"gender":5,
            "tts_language":99,"voice":"a.mp3",
            "expressions":[{"name":"普通","sprite":"a.webp"},{"name":"坏行"},"not an object"],
            "terms":[{"source":"s","target":"t"}],
            "presets":[
                {"name":"  Greeting  ","text":"hello","voice":"characters/c_1/presets/greeting.mp3"},
                {"name":"   ","text":"blank name"},{"name":"NoSpeech","text":"   "},
                {"name":"NoText"},{"name":"Extra","text":"kept","voice":4},"not an object"]})");

    store user_store(user_dir);
    REQUIRE(user_store.characters().size() == 1);
    const character &loaded = user_store.characters()[0];
    REQUIRE(loaded.id == "雪乃");
    REQUIRE(loaded.name == "雪乃");
    REQUIRE(file::exists(user_store.path("characters/雪乃/character.json")));
    REQUIRE_FALSE(file::exists(user_store.path("characters/c_1")));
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
}

TEST_CASE("loaders ignore empty folders and cap presets", "[data_io]") {
    const manotete::tests::temp_dir temp;
    const std::string &user_dir = temp.path();

    SECTION("directories without their json are skipped") {
        file::make_dir(file::join(user_dir, "characters/empty_dir"));
        file::make_dir(file::join(user_dir, "maps/d"));
        store user_store(user_dir);
        REQUIRE(user_store.characters().empty());
        REQUIRE(user_store.maps().empty());
    }

    SECTION("the preset list is capped") {
        const std::string character_dir =
            file::join(user_dir, "characters/c_1");

        file::make_dir(character_dir);
        std::string presets;

        for (std::size_t index = 0; index < max_presets + 4; ++index) {
            if (!presets.empty()) {
                presets += ",";
            }

            presets += "{\"name\": \"p" + std::to_string(index) +
                       "\", \"text\": \"line\"}";
        }

        write_file(file::join(character_dir, "character.json"),
                   "{\"id\": \"c_1\", \"name\": \"Yuki\", \"presets\": [" +
                       presets + "]}");

        store user_store(user_dir);
        REQUIRE(user_store.characters().size() == 1);
        REQUIRE(user_store.characters()[0].presets.size() == max_presets);
    }
}

TEST_CASE("load_maps parses stored json", "[data_io]") {
    const manotete::tests::temp_dir temp;
    const std::string &user_dir = temp.path();
    const std::string map_dir = file::join(user_dir, "maps/m_1");
    file::make_dir(map_dir);

    SECTION("scenes and adjacency parse") {
        write_file(file::join(map_dir, "map.json"),
                   R"({"id":"m_1","name":"校园","spawn_scene":9,
                       "scenes":[
                           {"name":"教室","image":"classroom.webp",
                            "position":[1.5,3.0,2.5],"yaw":90.0,"adjacent":[1,1,0,5]},
                           {"name":"走廊","adjacent":[0]}]})");

        store user_store(user_dir);
        REQUIRE(user_store.maps().size() == 1);
        const map &loaded = user_store.maps()[0];
        REQUIRE(loaded.id == "校园");
        REQUIRE(loaded.name == "校园");
        REQUIRE(file::exists(user_store.path("maps/校园/map.json")));
        REQUIRE_FALSE(file::exists(user_store.path("maps/m_1")));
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
    }

    SECTION("an unset spawn scene stays when scenes exist") {
        write_file(file::join(map_dir, "map.json"),
                   R"({"id": "m_1", "scenes": [{"name": "教室"}]})");

        store user_store(user_dir);
        REQUIRE(user_store.maps().size() == 1);
        const std::string name = localized(i18n_keys::mapNew);
        REQUIRE(user_store.maps()[0].id == name);
        REQUIRE(user_store.maps()[0].name == name);
        REQUIRE(user_store.maps()[0].spawn_scene == 0);
        REQUIRE(file::exists(user_store.path("maps/" + name + "/map.json")));
        REQUIRE_FALSE(file::exists(user_store.path("maps/m_1")));
    }

    SECTION("an absent background stays empty") {
        write_file(file::join(map_dir, "map.json"),
                   R"({"id": "m_1", "name": "旧地图"})");

        store user_store(user_dir);
        REQUIRE(user_store.maps().size() == 1);
        const map &loaded = user_store.maps()[0];
        REQUIRE(loaded.id == "旧地图");
        REQUIRE(loaded.name == "旧地图");
        REQUIRE(loaded.background.empty());
    }
}

TEST_CASE("map background persists through a save and reload", "[data_io]") {
    const manotete::tests::temp_dir temp;
    const std::string &user_dir = temp.path();

    const std::string written =
        "世界的故事\n\nThe bots hear this text.\n最后一行";

    {
        store user_store(user_dir);
        map &created = user_store.map_create();
        created.background = written;
        REQUIRE(user_store.map_save(created));

        const std::string path =
            user_store.path("maps/" + created.id + "/map.json");

        REQUIRE(file::read_text(path).find("\"background\"") !=
                std::string::npos);
    }

    {
        store user_store(user_dir);
        REQUIRE(user_store.maps().size() == 1);
        REQUIRE(user_store.maps()[0].background == written);
    }
}

TEST_CASE("expression_delete drops the sprite file once unreferenced",
          "[data_io]") {
    const manotete::tests::temp_dir temp;
    const std::string &user_dir = temp.path();
    store user_store(user_dir);
    character &created = user_store.character_create();
    created.expression_add("笑", "sprites/smile.webp");
    created.expression_add("大笑", "sprites/smile.webp");
    file::make_dir(user_store.path("sprites"));
    write_file(user_store.path("sprites/smile.webp"), "sprite");

    REQUIRE_FALSE(expression_delete(user_store, created, 2));
    REQUIRE(expression_delete(user_store, created, 0));
    REQUIRE(created.expressions.size() == 1);
    REQUIRE(file::exists(user_store.path("sprites/smile.webp")));
    REQUIRE(expression_delete(user_store, created, 0));
    REQUIRE(created.expressions.empty());
    REQUIRE_FALSE(file::exists(user_store.path("sprites/smile.webp")));
}
