#include "mano/game/data/model.h"

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "mano/engine/platform/file.h"
#include "mano/game/data/rename.h"
#include "mano/game/data/script.h"

#include "mano/tests/test_temp_dir.h"

namespace {

namespace file = mano::engine::platform::file;

using mano::game::data::character;
using mano::game::data::map;
using mano::game::data::script_document;
using mano::game::data::startup_renames;
using mano::game::data::store;

void write_stored(const std::string &user_dir, const std::string &relative,
                  const std::string &text) {
    const std::string path = file::join(user_dir, relative);
    const std::size_t slash = path.find_last_of("/\\");

    if (slash != std::string::npos) {
        const std::string parent = path.substr(0, slash);

        if (!file::exists(parent)) {
            REQUIRE(file::make_dir(parent));
        }
    }

    REQUIRE(file::write_text(path, text));
}

} // namespace

TEST_CASE("startup migration renames legacy folders to display names",
          "[data][migration]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    write_stored(user_dir, "characters/c_1/character.json",
                 R"({"id": "c_1", "name": "雪乃",
                     "voice": "characters/c_1/voice.mp3",
                     "expressions": [
                         {"name": "微笑", "sprite": "characters/c_1/smile.webp"}
                     ]})");

    write_stored(user_dir, "maps/m_1/map.json",
                 R"({"id": "m_1", "name": "校园",
                     "thumbnail": "maps/m_1/thumb.webp",
                     "scenes": [
                         {"name": "教室", "image": "maps/m_1/classroom.webp"}
                     ],
                     "musics": [
                         {"id": "bgm", "rel": "maps/m_1/bgm.ogg", "gain": 1.0}
                     ]})");

    write_stored(user_dir, "scripts/s_1/script.json",
                 R"({"id": "s_1", "name": "序章", "map_id": "m_1",
                     "scenes": [
                         {"name": "教室", "map_scene": 0,
                          "lines": [
                              {"text": "hi",
                               "voice": "scripts/s_1/voices/s001_l001.mp3",
                               "voice_ready": true,
                               "actors": [
                                   {"character_id": "c_1",
                                    "expression": "微笑"}
                               ]}
                          ]}
                     ]})");

    {
        store data(user_dir);

        REQUIRE(data.characters().size() == 1);
        REQUIRE(data.maps().size() == 1);
        REQUIRE(data.scripts().size() == 1);

        const character &actor = data.characters()[0];
        REQUIRE(actor.id == "雪乃");
        REQUIRE(actor.name == "雪乃");
        REQUIRE(actor.voice == "characters/雪乃/voice.mp3");
        REQUIRE(actor.expressions[0].sprite == "characters/雪乃/smile.webp");

        const map &level = data.maps()[0];
        REQUIRE(level.id == "校园");
        REQUIRE(level.name == "校园");
        REQUIRE(level.thumbnail == "maps/校园/thumb.webp");
        REQUIRE(level.scenes[0].image == "maps/校园/classroom.webp");
        REQUIRE(level.musics[0].rel == "maps/校园/bgm.ogg");

        const script_document &script = data.scripts()[0];
        REQUIRE(script.id == "序章");
        REQUIRE(script.name == "序章");
        REQUIRE(script.map_id == "校园");

        REQUIRE(script.scenes[0].lines[0].voice ==
                "scripts/序章/voices/s001_l001.mp3");

        REQUIRE(script.scenes[0].lines[0].actors[0].character_id == "雪乃");

        REQUIRE(file::exists(data.path("characters/雪乃/character.json")));
        REQUIRE(file::exists(data.path("maps/校园/map.json")));
        REQUIRE(file::exists(data.path("scripts/序章/script.json")));
        REQUIRE_FALSE(file::exists(data.path("characters/c_1")));
        REQUIRE_FALSE(file::exists(data.path("maps/m_1")));
        REQUIRE_FALSE(file::exists(data.path("scripts/s_1")));

        const startup_renames &renames = data.load_renames();

        REQUIRE(
            renames.characters ==
            std::vector<std::pair<std::string, std::string>>{{"c_1", "雪乃"}});
    }

    {
        store reopened(user_dir);
        REQUIRE(reopened.load_renames().characters.empty());
        REQUIRE(reopened.characters()[0].id == "雪乃");
        REQUIRE(reopened.maps()[0].id == "校园");
        REQUIRE(reopened.scripts()[0].id == "序章");
        REQUIRE(reopened.scripts()[0].map_id == "校园");

        REQUIRE(reopened.scripts()[0].scenes[0].lines[0].voice ==
                "scripts/序章/voices/s001_l001.mp3");
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("startup migration appends a suffix to folded duplicates",
          "[data][migration]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    write_stored(user_dir, "characters/x1/character.json",
                 R"({"id": "x1", "name": "Alice"})");

    write_stored(user_dir, "characters/x2/character.json",
                 R"({"id": "x2", "name": "alice"})");

    {
        store data(user_dir);

        REQUIRE(data.characters().size() == 2);
        REQUIRE(data.characters()[0].id == "Alice");
        REQUIRE(data.characters()[1].id == "alice 2");
        REQUIRE(data.characters()[1].name == "alice 2");

        REQUIRE(file::exists(data.path("characters/Alice/character.json")));
        REQUIRE(file::exists(data.path("characters/alice 2/character.json")));

        const startup_renames &renames = data.load_renames();

        REQUIRE(renames.characters ==
                std::vector<std::pair<std::string, std::string>>{
                    {"x1", "Alice"}, {"x2", "alice 2"}});
    }

    {
        store reopened(user_dir);
        REQUIRE(reopened.load_renames().characters.empty());
        REQUIRE(reopened.characters()[0].name == "Alice");
        REQUIRE(reopened.characters()[1].name == "alice 2");
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("startup migration swaps folders through staged moves",
          "[data][migration]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    write_stored(user_dir, "characters/a/character.json",
                 R"({"id": "a", "name": "B"})");

    write_stored(user_dir, "characters/b/character.json",
                 R"({"id": "b", "name": "A"})");

    {
        store data(user_dir);

        REQUIRE(data.characters().size() == 2);
        REQUIRE(data.characters()[0].id == "B");
        REQUIRE(data.characters()[1].id == "A");

        REQUIRE(file::exists(data.path("characters/B/character.json")));
        REQUIRE(file::exists(data.path("characters/A/character.json")));
        REQUIRE_FALSE(file::exists(data.path("characters/a")));
        REQUIRE_FALSE(file::exists(data.path("characters/b")));
    }

    {
        store reopened(user_dir);
        REQUIRE(reopened.characters().size() == 2);

        bool has_b = false;
        bool has_a = false;

        for (const character &item : reopened.characters()) {
            REQUIRE(item.id == item.name);
            has_b = has_b || item.id == "B";
            has_a = has_a || item.id == "A";
        }

        REQUIRE(has_b);
        REQUIRE(has_a);
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("startup migration repairs names unusable as folders",
          "[data][migration]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    write_stored(user_dir, "characters/old/character.json",
                 R"({"id": "old", "name": "a:b."})");

    {
        store data(user_dir);

        REQUIRE(data.characters().size() == 1);
        REQUIRE(data.characters()[0].id == "a_b");
        REQUIRE(data.characters()[0].name == "a_b");
        REQUIRE(file::exists(data.path("characters/a_b/character.json")));
        REQUIRE_FALSE(file::exists(data.path("characters/old")));
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("renaming cascades through scripts", "[data][migration][rename]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    {
        store data(user_dir);

        data.character_create();
        REQUIRE(mano::game::data::character_rename(data, 0, "Yuki").empty());

        data.map_create();
        REQUIRE(mano::game::data::map_rename(data, 0, "Campus").empty());

        script_document &script = data.script_create("Story");
        script.map_id = "Campus";

        const int scene_index = script.scene_add("hall", 0);

        const int line_index =
            script.line_add(static_cast<std::size_t>(scene_index), "hi");

        auto &line = script.scenes[static_cast<std::size_t>(scene_index)]
                         .lines[static_cast<std::size_t>(line_index)];

        line.voice = "scripts/Story/voices/s001_l001.mp3";
        line.voice_ready = true;

        mano::game::data::script_actor actor;
        actor.character_id = "Yuki";
        actor.expression = "smile";
        line.actors.push_back(actor);

        REQUIRE(data.script_save(script));
    }

    {
        store data(user_dir);
        REQUIRE(data.scripts().size() == 1);

        REQUIRE(mano::game::data::character_rename(data, 0, "Hana").empty());

        REQUIRE(data.scripts()[0].scenes[0].lines[0].actors[0].character_id ==
                "Hana");

        REQUIRE(mano::game::data::map_rename(data, 0, "School").empty());
        REQUIRE(data.scripts()[0].map_id == "School");

        REQUIRE(mano::game::data::script_rename(data, 0, "Prologue").empty());

        REQUIRE(data.scripts()[0].id == "Prologue");
        REQUIRE(data.scripts()[0].name == "Prologue");

        REQUIRE(data.scripts()[0].scenes[0].lines[0].voice ==
                "scripts/Prologue/voices/s001_l001.mp3");

        REQUIRE(file::exists(data.path("scripts/Prologue/script.json")));
        REQUIRE_FALSE(file::exists(data.path("scripts/Story")));
        REQUIRE(file::exists(data.path("characters/Hana/character.json")));
        REQUIRE(file::exists(data.path("maps/School/map.json")));
    }

    {
        store reopened(user_dir);
        REQUIRE(reopened.characters()[0].id == "Hana");
        REQUIRE(reopened.maps()[0].id == "School");
        REQUIRE(reopened.scripts()[0].id == "Prologue");
        REQUIRE(reopened.scripts()[0].map_id == "School");

        REQUIRE(
            reopened.scripts()[0].scenes[0].lines[0].actors[0].character_id ==
            "Hana");

        REQUIRE(reopened.scripts()[0].scenes[0].lines[0].voice ==
                "scripts/Prologue/voices/s001_l001.mp3");
    }

    mano::tests::remove_temp_dir(user_dir);
}
