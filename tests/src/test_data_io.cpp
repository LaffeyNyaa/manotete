#include <array>
#include <cstdint>
#include <string>
#include <tuple>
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

using namespace manotete::game::data;
using manotete::tests::localized;
using manotete::tests::temp_dir;
using manotete::tests::write_file;
} // namespace

TEST_CASE("data round trips through the user directory", "[data_io]") {
    const temp_dir temp;
    const std::string &user_dir = temp.path();

    SECTION("a saved character reloads from its renamed folder") {
        const std::string persona =
            "你是雪乃，\n说话简短。\nStay in character.";

        store user_store(user_dir);
        character &created = user_store.character_create();
        created.name = "雪乃";
        created.color = {140, 160, 255};
        created.persona = persona;
        created.expression_add("普通", "sprites/normal.webp");
        created.term_add()->source = "魔贴";
        preset *greeting = created.preset_add();
        greeting->name = "打招呼";
        greeting->text = "你好。";
        greeting->voice = "characters/雪乃/presets/greeting.ogg";
        std::ignore = user_store.character_save(created);

        store reopened(user_dir);
        const character &loaded = reopened.characters().at(0);
        REQUIRE(loaded.id == "雪乃");
        REQUIRE(loaded.color == std::array<std::uint8_t, 3>{140, 160, 255});
        REQUIRE(loaded.persona == persona);
        REQUIRE(loaded.expressions.at(0).sprite == "sprites/normal.webp");

        REQUIRE(loaded.presets.at(0).voice ==
                "characters/雪乃/presets/greeting.ogg");

        const std::string fallback = localized(i18n_keys::characterNew);

        REQUIRE_FALSE(
            file::file_io::exists(reopened.path("characters/" + fallback)));

        REQUIRE(reopened.character_delete(0));
        REQUIRE(reopened.characters().empty());
    }

    SECTION("stored json is sanitised on load") {
        const std::string dir =
            file::join({.directory = user_dir, .name = "characters/c_1"});

        file::file_io::make_dir(dir);

        write_file(
            file::join({.directory = dir, .name = "character.json"}),
            R"({"id":"c_1","name":"雪乃","color":[300,-20,100],"gender":5,
                 "expressions":[{"name":"普通","sprite":"a.webp"},{"name":"坏行"},"not an object"],
                 "presets":[{"name":"  Greeting  ","text":"hello","voice":"characters/c_1/presets/greeting.mp3"},{"name":"   ","text":"blank name"},{"name":"NoSpeech","text":"   "},{"name":"NoText"},{"name":"Extra","text":"kept","voice":4},"not an object"]})");

        store user_store(user_dir);
        const character &loaded = user_store.characters().at(0);
        REQUIRE(loaded.id == "雪乃");
        REQUIRE(loaded.color == std::array<std::uint8_t, 3>{255, 0, 100});
        REQUIRE(loaded.presets.size() == 2);
        REQUIRE(loaded.presets.at(1).voice.empty());
        REQUIRE_FALSE(file::file_io::exists(user_store.path("characters/c_1")));
    }

    SECTION("scenes carry their position, yaw and adjacency") {
        const std::string map_dir =
            file::join({.directory = user_dir, .name = "maps/m_1"});

        file::file_io::make_dir(map_dir);

        write_file(file::join({.directory = map_dir, .name = "map.json"}),
                   R"({"id":"m_1","name":"校园","spawn_scene":9,"scenes":[
                       {"name":"教室","image":"classroom.webp","position":[1.5,3.0,2.5],"yaw":90.0,"adjacent":[1,1,0,5]},
                       {"name":"走廊","adjacent":[0]}]})");

        store user_store(user_dir);
        const map &loaded = user_store.maps().at(0);
        REQUIRE(loaded.id == "校园");
        REQUIRE(loaded.spawn_scene == 1);
        REQUIRE(loaded.scenes.at(0).position.at(1) == 3.0F);
        REQUIRE(loaded.scenes.at(0).yaw == 90.0F);
        REQUIRE(loaded.scenes.at(0).adjacent == std::vector<int>{1});
        REQUIRE_FALSE(loaded.scene_is_adjacent(0, 0));
    }

    SECTION("the background survives a save and reload") {
        const std::string written = "世界的故事\n\nThe bots hear this text.";

        {
            store user(user_dir);
            map &m = user.map_create();
            m.background = written;
            REQUIRE(user.map_save(m));
            const std::string path = user.path("maps/" + m.id + "/map.json");

            REQUIRE(file::file_io::read_text(path).find("\"background\"") !=
                    std::string::npos);
        }

        store reopened(user_dir);
        REQUIRE(reopened.maps().at(0).background == written);
    }
}
