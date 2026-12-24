#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/storage.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace data = manotete::game::data;
namespace file = manotete::engine::platform::file;

using manotete::tests::temp_dir;
using manotete::tests::write_file;

constexpr std::string_view clamps =
    R"({"id":"s_1","name":"intro","map_id":"m_1","scenes":[{"name":"hall","map_scene":-4,"lines":[{"text":"hi","music_id":"bgm","voice_ready":true,"actors":[{"character_id":"c_1","expression":"smile","position":2},{"character_id":"c_1","expression":"smile"},{"character_id":"c_2","expression":"smile","position":9},{"character_id":"c_3","expression":"smile"}]},"bad"]},"bad"]})";

constexpr std::string_view tones =
    R"({"id":"s_1","name":"tones","scenes":[{"name":"hall","lines":[{"text":"missing"},{"text":"high","tone":99},{"text":"removed","tone":7},{"text":"negative","tone":-1},{"text":"text","tone":"loud"},{"text":"valid","tone":6}]}]})";
} // namespace

TEST_CASE("script documents, assets and tones round trip", "[script]") {
    SECTION("scene and line edits keep their order") {
        data::script_document script;
        REQUIRE(script.scene_add("a", 0) == 0);
        REQUIRE(script.scene_add("b", 1) == 1);
        REQUIRE(script.scene_add("c", 2) == 2);
        REQUIRE(script.line_add(0, "l1") == 0);
        REQUIRE(script.line_add(0, "l2") == 1);
        script.line_add(0, "l3");
        script.scene_move(0, 2);
        REQUIRE(script.scenes.at(0).name == "b");
        REQUIRE(script.scenes.at(2).name == "a");
        script.line_move({.scene = 2, .line = 0}, 2);
        REQUIRE(script.scenes.at(2).lines.at(0).text == "l2");
    }

    SECTION("script_assets collects deduplicated references") {
        const temp_dir temp;
        data::store user_store(temp.path());
        data::character &actor = user_store.character_create();
        actor.expression_add("smile", "sprites/smile.webp");
        data::map &bound_map = user_store.map_create();

        const int hall = bound_map.scene_add(
            "hall", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});

        bound_map.scenes.at(hall).image = "scenes/hall.webp";

        bound_map.music_add(
            data::music_track{.id = "bgm", .name = "", .rel = "music/bgm.ogg"});

        data::script_document script;
        script.map_id = bound_map.id;
        const int entry = script.scene_add("entry", hall);

        data::script_line &line = script.scenes.at(entry).lines.at(
            script.line_add(entry, "hi").value_or(0));

        line.music_id = "bgm";
        line.voice_ready = true;
        line.voice = "scripts/script_001/voices/s001_l001.ogg";

        line.actors.push_back(
            {.character_id = actor.id, .expression = "smile"});

        line.actors.push_back(
            {.character_id = "missing", .expression = "smile"});

        const std::vector<std::string> assets{
            "scenes/hall.webp",
            "music/bgm.ogg",
            "sprites/smile.webp",
            "scripts/script_001/voices/s001_l001.ogg",
        };

        REQUIRE(data::script_assets(script, user_store) == assets);

        line.actors.push_back(
            {.character_id = actor.id, .expression = "smile"});

        REQUIRE(data::script_assets(script, user_store) == assets);
    }

    SECTION("load_scripts parses defensively and keeps tones") {
        const temp_dir strict;

        write_file(file::join({
                       .directory = strict.path(),
                       .name = "scripts/s_1/script.json",
                   }),
                   clamps);

        data::store parsed(strict.path());
        REQUIRE(parsed.scripts().size() == 1);
        const data::script_document &script = parsed.scripts().at(0);
        REQUIRE_FALSE(script.scenes.at(0).map_scene.has_value());
        REQUIRE(script.scenes.at(0).lines.size() == 1);
        REQUIRE(script.scenes.at(0).lines.at(0).actors.size() == 3);
        REQUIRE(script.scenes.at(0).lines.at(0).actors.at(1).position == 0);
        const temp_dir lenient;

        write_file(file::join({
                       .directory = lenient.path(),
                       .name = "scripts/s_1/script.json",
                   }),
                   tones);

        data::store toned(lenient.path());
        const data::script_document &lines = toned.scripts().at(0);
        REQUIRE(lines.scenes.at(0).lines.at(1).tone == data::tts_tone::Default);
        REQUIRE(lines.scenes.at(0).lines.at(5).tone == data::tts_tone::Fearful);
    }

    SECTION("a created script reaches disk on save and keeps its tone") {
        const temp_dir temp;
        data::store user_store(temp.path());
        data::script_document &created = user_store.script_create("Story");

        REQUIRE_FALSE(file::file_io::exists(user_store.script_dir(created) +
                                            "/script.json"));

        created.scene_add("hall", 0);
        created.line_add(0, "hello");
        created.scenes.at(0).lines.at(0).tone = data::tts_tone::Fearful;
        REQUIRE(user_store.script_save(created));
        data::store reopened(temp.path());

        REQUIRE(reopened.scripts().at(0).scenes.at(0).lines.at(0).tone ==
                data::tts_tone::Fearful);

        REQUIRE(reopened.script_delete(0));
        REQUIRE_FALSE(reopened.script_delete(0));
    }
}
