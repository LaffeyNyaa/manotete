#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/package_parts.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace i18n = manotete::engine::i18n;
namespace file = manotete::engine::platform::file;
namespace pkg = manotete::game::script;

using namespace manotete::game::data;
using manotete::tests::localized;
using manotete::tests::message_named;
using manotete::tests::temp_dir;
using manotete::tests::write_file;
} // namespace

TEST_CASE("script package pieces export, import and fail",
          "[script][package]") {
    SECTION("a failure carries the localized reason") {
        const pkg::package_result plain =
            pkg::fail(i18n::key::scriptErrorAsset);

        REQUIRE_FALSE(plain.ok);
        REQUIRE(plain.error == localized(i18n::key::scriptErrorAsset));

        const pkg::package_result named =
            pkg::fail_named(i18n::key::scriptErrorNameTaken, "Story");

        REQUIRE(named.error ==
                message_named(i18n::key::scriptErrorNameTaken, "Story"));
    }

    SECTION("bytes land with the directories their path names") {
        const temp_dir temp;
        const std::string nested = temp.path() + "/deep/deeper/blob.bin";
        const std::vector<std::uint8_t> payload{1, 2, 3};

        REQUIRE(pkg::write_bytes(nested, payload));
        REQUIRE(file::read(nested) == payload);

        write_file(temp.path() + "/file", "not a directory");

        REQUIRE_FALSE(pkg::write_bytes(temp.path() + "/file/child", {9}));
    }

    SECTION("a document round trips through its JSON shape") {
        script_document script;
        script.id = "Story";
        script.name = "Story";
        script.map_id = "Campus";
        std::ignore = script.scene_add("hall", 3);
        std::ignore = script.scene_add("roof", -1);
        REQUIRE(script.line_add(0, "hello"));

        script_line &line = script.scenes.at(0).lines.at(0);
        line.speaker = "Yuki";
        line.spoken_text = "你好";
        line.voice = "scripts/Story/voices/s001_l001.mp3";
        line.voice_ready = true;
        line.tone = tts_tone::Gentle;
        line.music_id = "bgm";

        line.actors.push_back(
            {.character_id = "Yuki", .expression = "smile", .position = 1});

        const pkg::json encoded = pkg::script_to_json(script);
        const pkg::json written = encoded.at("scenes").at(0).at("lines").at(0);

        REQUIRE(encoded.at("id") == "Story");
        REQUIRE(encoded.at("scenes").at(0).at("map_scene") == 3);
        REQUIRE(encoded.at("scenes").at(1).at("lines").empty());
        REQUIRE(written.at("voice_ready") == true);
        REQUIRE(written.at("tone") == static_cast<int>(tts_tone::Gentle));
        REQUIRE(written.at("actors").at(0).at("position") == 1);

        script_document back;
        REQUIRE(pkg::script_from_json(pkg::json::parse(encoded.dump()), back));

        REQUIRE(back.id == "Story");
        REQUIRE(back.map_id == "Campus");
        REQUIRE(back.scenes.size() == 2);
        REQUIRE(back.scenes.at(1).name == "roof");
        REQUIRE_FALSE(back.scenes.at(1).map_scene.has_value());

        const script_line &restored = back.scenes.at(0).lines.at(0);

        REQUIRE(restored.text == "hello");
        REQUIRE(restored.spoken_text == "你好");
        REQUIRE(restored.voice == "scripts/Story/voices/s001_l001.mp3");
        REQUIRE(restored.voice_ready);
        REQUIRE(restored.tone == tts_tone::Gentle);
        REQUIRE(restored.music_id == "bgm");
        REQUIRE(restored.actors.at(0).character_id == "Yuki");
    }

    SECTION("hostile JSON keeps the defaults and bounds the cast") {
        const pkg::json root = pkg::json::parse(R"({
            "scenes": [
                {"name": 5, "map_scene": -7, "lines": [
                    {"text": "a", "tone": 99, "voice_ready": "yes", "actors": [
                        1,
                        {"character_id": "A", "expression": "e", "position": 9},
                        {"character_id": "B", "expression": "e"},
                        {"character_id": "C", "expression": "e", "position": -2},
                        {"character_id": "D", "expression": "e"}
                    ]},
                    {"speaker": "no text"},
                    "a string among lines"
                ]},
                "a string among scenes",
                {"name": "empty", "lines": "not an array"}
            ]
        })");

        script_document back;
        REQUIRE(pkg::script_from_json(root, back));

        REQUIRE(back.name == localized(i18n::key::scriptNew));
        REQUIRE(back.id.empty());
        REQUIRE(back.scenes.size() == 2);
        REQUIRE(back.scenes.at(0).name == localized(i18n::key::labelScene));
        REQUIRE_FALSE(back.scenes.at(0).map_scene.has_value());
        REQUIRE(back.scenes.at(0).lines.size() == 2);
        REQUIRE(back.scenes.at(0).lines.at(1).text.empty());
        REQUIRE(back.scenes.at(1).lines.empty());

        const script_line &line = back.scenes.at(0).lines.at(0);

        REQUIRE(line.speaker.empty());
        REQUIRE(line.tone == tts_tone::Default);
        REQUIRE_FALSE(line.voice_ready);
        REQUIRE(line.actors.size() == script_actor_limit);
        REQUIRE(line.actors.at(0).position == 2);
        REQUIRE(line.actors.at(2).character_id == "C");

        script_document rejected;
        REQUIRE_FALSE(pkg::script_from_json(pkg::json("a string"), rejected));
    }

    SECTION("the map object stops at what a package can place") {
        REQUIRE(pkg::map_to_json(nullptr).empty());

        map bound;
        bound.id = "Campus";
        bound.name = "Campus";
        bound.thumbnail = "maps/Campus/thumb.webp";
        bound.background = "the world's standing setup";

        std::ignore = bound.scene_add(
            "hall", {.position = {1.0F, 2.0F, 3.0F}, .yaw = 0.5F});

        std::ignore = bound.scene_add("roof", {});
        bound.scenes.at(0).image = "maps/Campus/hall.webp";
        bound.scenes.at(0).music_id = "bgm";
        bound.scenes.at(0).add_adjacent(1);

        bound.music_add({
            .id = "bgm",
            .name = "BGM",
            .rel = "maps/Campus/bgm.ogg",
            .gain = 1.0F,
            .global = false,
        });

        const pkg::json encoded = pkg::map_to_json(&bound);
        const pkg::json &scene = encoded.at("scenes").at(0);

        REQUIRE(encoded.at("thumbnail") == "maps/Campus/thumb.webp");
        REQUIRE(encoded.at("spawn_scene") == 0);
        REQUIRE(scene.at("name") == "hall");
        REQUIRE(scene.at("position").at(2) == 3.0F);
        REQUIRE(scene.at("indoor_echo") == false);
        REQUIRE(scene.at("adjacent") == pkg::json::array({1}));
        REQUIRE(encoded.at("musics").at(0).at("rel") == "maps/Campus/bgm.ogg");
        REQUIRE(encoded.at("musics").at(0).at("gain") == 1.0F);

        // The script manifest's snapshot carries the map's Background so the
        // exported script describes the world the bots were told about; the
        // library's map.json and a map package still ship the stored file
        // verbatim.
        REQUIRE(encoded.at("background") == "the world's standing setup");
    }

    SECTION("find_map answers only for a stored id") {
        const temp_dir temp;
        store data(temp.path());
        map &stored = data.map_create();
        stored.id = "Campus";

        REQUIRE(pkg::find_map(data, "Campus") == &stored);
        REQUIRE(pkg::find_map(data, "campus") == nullptr);
        REQUIRE(pkg::find_map(data, "") == nullptr);
    }
}
