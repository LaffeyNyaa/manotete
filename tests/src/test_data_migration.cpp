#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/data/script.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace file = manotete::engine::platform::file;

using namespace manotete::game::data;
using manotete::tests::temp_dir;
using manotete::tests::write_file;
using rename_pair = std::pair<std::string, std::string>;
} // namespace

TEST_CASE("startup migration renames legacy folders and cascades renames",
          "[data][migration][rename]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();

    SECTION("ids rewind to the display name everywhere") {
        write_file(
            file::join({
                .directory = user_dir,
                .name = "characters/c_1/character.json",
            }),
            R"({"id":"c_1","name":"雪乃","voice":"characters/c_1/voice.mp3","expressions":[{"name":"微笑","sprite":"characters/c_1/smile.webp"}]})");

        write_file(
            file::join({.directory = user_dir, .name = "maps/m_1/map.json"}),
            R"({"id":"m_1","name":"校园","thumbnail":"maps/m_1/thumb.webp","scenes":[{"name":"教室","image":"maps/m_1/classroom.webp"}]})");

        write_file(
            file::join(
                {.directory = user_dir, .name = "scripts/s_1/script.json"}),
            R"({"id":"s_1","name":"序章","map_id":"m_1","scenes":[{"name":"教室","lines":[{"text":"hi","voice":"scripts/s_1/voices/s001_l001.mp3","actors":[{"character_id":"c_1","expression":"微笑"}]}]}]})");

        {
            store data(user_dir);

            REQUIRE(data.characters().at(0).voice ==
                    "characters/雪乃/voice.mp3");

            REQUIRE(data.maps().at(0).thumbnail == "maps/校园/thumb.webp");

            const script_line &line =
                data.scripts().at(0).scenes.at(0).lines.at(0);

            REQUIRE(data.scripts().at(0).map_id == "校园");
            REQUIRE(line.voice == "scripts/序章/voices/s001_l001.mp3");
            REQUIRE(line.actors.at(0).character_id == "雪乃");
            REQUIRE(file::file_io::exists(data.path("maps/校园/map.json")));
            REQUIRE_FALSE(file::file_io::exists(data.path("characters/c_1")));
            REQUIRE_FALSE(file::file_io::exists(data.path("scripts/s_1")));
            const auto renames = data.load_renames().characters;
            REQUIRE(renames == std::vector<rename_pair>{{"c_1", "雪乃"}});
        }

        store reopened(user_dir);
        REQUIRE(reopened.load_renames().characters.empty());
    }

    SECTION("folded duplicates get a suffix") {
        write_file(file::join({
                       .directory = user_dir,
                       .name = "characters/x1/character.json",
                   }),
                   R"({"id": "x1", "name": "Alice"})");

        write_file(file::join({
                       .directory = user_dir,
                       .name = "characters/x2/character.json",
                   }),
                   R"({"id": "x2", "name": "alice"})");

        store data(user_dir);
        REQUIRE(data.characters().at(1).id == "alice 2");

        REQUIRE(data.load_renames().characters ==
                std::vector<rename_pair>{{"x1", "Alice"}, {"x2", "alice 2"}});
    }

    SECTION("the character framing flag falls through to each expression") {
        write_file(
            file::join({
                .directory = user_dir,
                .name = "characters/旧角色/character.json",
            }),
            R"({"id":"旧角色","name":"旧角色","humanoid":false,"expressions":[{"name":"全身","sprite":"full.webp"}]})");

        store data(user_dir);
        REQUIRE(data.characters().at(0).expressions.at(0).non_humanoid);

        const std::string rewritten = file::file_io::read_text(
            data.path("characters/旧角色/character.json"));

        REQUIRE(rewritten.find("\"humanoid\"") == std::string::npos);
        REQUIRE(rewritten.find("\"non_humanoid\": true") != std::string::npos);
    }

    SECTION("an expression names its own framing") {
        write_file(
            file::join({
                .directory = user_dir,
                .name = "characters/雪乃/character.json",
            }),
            R"({"id":"雪乃","name":"雪乃","expressions":[{"name":"全身","sprite":"full.webp","non_humanoid":true},{"name":"半身","sprite":"bust.webp"}]})");

        store data(user_dir);
        const character &loaded = data.characters().at(0);
        REQUIRE(loaded.expressions.at(0).non_humanoid);
        REQUIRE_FALSE(loaded.expressions.at(1).non_humanoid);
    }

    SECTION("swapped names move through a staged folder") {
        write_file(file::join({
                       .directory = user_dir,
                       .name = "characters/a/character.json",
                   }),
                   R"({"id": "a", "name": "B"})");

        write_file(file::join({
                       .directory = user_dir,
                       .name = "characters/b/character.json",
                   }),
                   R"({"id": "b", "name": "A"})");

        store data(user_dir);
        REQUIRE(data.characters().at(0).id == "B");
        REQUIRE(data.characters().at(1).id == "A");
        REQUIRE_FALSE(file::file_io::exists(data.path("characters/a")));
        REQUIRE_FALSE(file::file_io::exists(data.path("characters/b")));
    }

    SECTION("renaming cascades through scripts") {
        {
            store data(user_dir);
            data.character_create();
            REQUIRE(store::character_rename(data, 0, "Yuki").empty());
            data.map_create();
            REQUIRE(store::map_rename(data, 0, "Campus").empty());
            script_document &script = data.script_create("Story");
            script.map_id = "Campus";
            REQUIRE(script.scene_add("hall", 0) == 0);
            REQUIRE(script.line_add(0, "hi") == 0);
            script_line &line = script.scenes.at(0).lines.at(0);
            line.voice = "scripts/Story/voices/s001_l001.ogg";

            line.actors.push_back(
                {.character_id = "Yuki", .expression = "smile"});

            REQUIRE(data.script_save(script));
        }

        {
            store data(user_dir);
            REQUIRE(store::character_rename(data, 0, "Hana").empty());

            const script_line &line =
                data.scripts().at(0).scenes.at(0).lines.at(0);

            REQUIRE(line.actors.at(0).character_id == "Hana");
            REQUIRE(store::map_rename(data, 0, "School").empty());
            REQUIRE(store::script_rename(data, 0, "Prologue").empty());
            REQUIRE(line.voice == "scripts/Prologue/voices/s001_l001.ogg");
            REQUIRE_FALSE(file::file_io::exists(data.path("scripts/Story")));
        }
    }
}
