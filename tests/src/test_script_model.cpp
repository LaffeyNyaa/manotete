#include "mano/game/data/script.h"

#include <fstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mano/engine/platform/file.h"
#include "mano/game/data/model.h"
#include "mano/game/data/storage.h"

#include "mano/tests/test_temp_dir.h"

namespace {

using mano::game::data::character;
using mano::game::data::map;
using mano::game::data::music_track;
using mano::game::data::script_actor;
using mano::game::data::script_assets;
using mano::game::data::script_document;
using mano::game::data::script_line;
using mano::game::data::script_name_available;
using mano::game::data::script_name_trim;
using mano::game::data::script_voice_name;
using mano::game::data::store;
using mano::game::data::tts_tone;

void write_file(const std::string &path, const std::string &text) {
    std::ofstream stream(path, std::ios::binary);
    stream << text;
}

std::vector<std::string> scene_names(const script_document &script) {
    std::vector<std::string> names;

    for (const auto &entry : script.scenes) {
        names.push_back(entry.name);
    }

    return names;
}

std::vector<std::string> line_texts(const script_document &script,
                                    std::size_t scene_index) {
    std::vector<std::string> texts;

    for (const auto &line : script.scenes[scene_index].lines) {
        texts.push_back(line.text);
    }

    return texts;
}

} // namespace

TEST_CASE("script_document reorders scenes and lines", "[script]") {
    script_document script;
    REQUIRE(script.scene_add("a", 0) == 0);
    REQUIRE(script.scene_add("b", 1) == 1);
    REQUIRE(script.scene_add("c", 2) == 2);
    REQUIRE(script.line_add(0, "l1") == 0);
    REQUIRE(script.line_add(0, "l2") == 1);
    REQUIRE(script.line_add(0, "l3") == 2);
    REQUIRE(script.line_add(9, "x") == -1);

    script.scene_move(0, 2);
    REQUIRE(scene_names(script) == std::vector<std::string>{"b", "c", "a"});

    script.line_move(2, 0, 2);

    REQUIRE(line_texts(script, 2) ==
            std::vector<std::string>{"l2", "l3", "l1"});

    script.scene_remove(1);
    REQUIRE(scene_names(script) == std::vector<std::string>{"b", "a"});

    REQUIRE(line_texts(script, 1) ==
            std::vector<std::string>{"l2", "l3", "l1"});

    script.line_remove(1, 1);
    REQUIRE(line_texts(script, 1) == std::vector<std::string>{"l2", "l1"});

    script.scene_move(9, 0);
    script.scene_remove(9);
    script.line_move(9, 0, 1);
    script.line_move(1, 9, 0);
    script.line_remove(9, 0);
    script.line_remove(1, 9);
    REQUIRE(scene_names(script) == std::vector<std::string>{"b", "a"});
    REQUIRE(line_texts(script, 1) == std::vector<std::string>{"l2", "l1"});
}

TEST_CASE("script names ignore case and outer whitespace", "[script]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    {
        store user_store(user_dir);
        user_store.script_create("Story");
        user_store.script_create("中文 剧本");

        REQUIRE(script_name_trim(" \tStory\r\n") == "Story");
        REQUIRE(script_name_trim("  中文剧本  ") == "中文剧本");
        REQUIRE_FALSE(script_name_available(user_store, " \t\r\n"));
        REQUIRE_FALSE(script_name_available(user_store, "story"));
        REQUIRE_FALSE(script_name_available(user_store, " STORY "));
        REQUIRE(script_name_available(user_store, "Story", 0));
        REQUIRE_FALSE(script_name_available(user_store, "story", 1));
        REQUIRE_FALSE(script_name_available(user_store, " 中文 剧本 "));
        REQUIRE(script_name_available(user_store, "中文 剧本", 1));
        REQUIRE(script_name_available(user_store, "中文剧本"));
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("script_voice_name is deterministic and one-based", "[script]") {
    REQUIRE(script_voice_name(0, 0) == "s001_l001.mp3");
    REQUIRE(script_voice_name(11, 6) == "s012_l007.mp3");
    REQUIRE(script_voice_name(999, 999) == "s1000_l1000.mp3");
}

TEST_CASE("script_assets collects and deduplicates referenced files",
          "[script]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    {
        store user_store(user_dir);

        character &actor_character = user_store.character_create();
        const std::string character_id = actor_character.id;
        actor_character.expression_add("neutral", "sprites/neutral.webp");
        actor_character.expression_add("smile", "sprites/smile.webp");

        map &bound_map = user_store.map_create();
        const std::string map_id = bound_map.id;
        bound_map.scene_add("hall", 0.0f, 0.0f, 0.0f, 0.0f);
        bound_map.scenes[0].image = "scenes/hall.webp";
        music_track track;
        track.id = "bgm";
        track.rel = "music/bgm.ogg";
        bound_map.music_add(track);

        script_document script;
        script.map_id = map_id;

        const int scene_index = script.scene_add("entry", 0);

        const int line_index =
            script.line_add(static_cast<std::size_t>(scene_index), "hello");

        script_line &line = script.scenes[static_cast<std::size_t>(scene_index)]
                                .lines[static_cast<std::size_t>(line_index)];

        line.music_id = "bgm";

        script_actor actor;
        actor.character_id = character_id;
        actor.expression = "smile";
        line.actors.push_back(actor);
        line.voice_ready = true;
        line.voice = "scripts/script_001/voices/s001_l001.mp3";

        script_actor unknown;
        unknown.character_id = "missing";
        unknown.expression = "smile";
        line.actors.push_back(unknown);

        const std::vector<std::string> assets =
            script_assets(script, user_store);

        REQUIRE(assets == std::vector<std::string>{
                              "scenes/hall.webp", "music/bgm.ogg",
                              "sprites/smile.webp",
                              "scripts/script_001/voices/s001_l001.mp3"});

        const int invalid_scene = script.scene_add("invalid", 99);
        const int invalid_line = script.line_add(invalid_scene, "skip");

        script.scenes[static_cast<std::size_t>(invalid_scene)]
            .lines[static_cast<std::size_t>(invalid_line)]
            .music_id = "missing";

        const int duplicate_scene = script.scene_add("repeat", 0);

        const int duplicate_line =
            script.line_add(static_cast<std::size_t>(duplicate_scene), "again");

        script.scenes[static_cast<std::size_t>(duplicate_scene)]
            .lines[static_cast<std::size_t>(duplicate_line)]
            .music_id = "bgm";

        script.scenes[static_cast<std::size_t>(duplicate_scene)]
            .lines[static_cast<std::size_t>(duplicate_line)]
            .voice_ready = true;

        script.scenes[static_cast<std::size_t>(duplicate_scene)]
            .lines[static_cast<std::size_t>(duplicate_line)]
            .voice = "scripts/script_001/voices/s001_l001.mp3";

        script.scenes[static_cast<std::size_t>(duplicate_scene)]
            .lines[static_cast<std::size_t>(duplicate_line)]
            .actors.push_back(actor);

        REQUIRE(script_assets(script, user_store) == assets);
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("script_assets reads music per line and deduplicates", "[script]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    {
        store user_store(user_dir);

        map &bound_map = user_store.map_create();
        music_track first;
        first.id = "bgm1";
        first.rel = "music/bgm1.ogg";
        bound_map.music_add(first);
        music_track second;
        second.id = "bgm2";
        second.rel = "music/bgm2.ogg";
        bound_map.music_add(second);

        script_document script;
        script.map_id = bound_map.id;
        const int scene_index = script.scene_add("entry", -1);

        const int first_line = script.line_add(scene_index, "a");
        const int second_line = script.line_add(scene_index, "b");
        const int third_line = script.line_add(scene_index, "c");

        std::vector<script_line> &lines =
            script.scenes[static_cast<std::size_t>(scene_index)].lines;

        lines[static_cast<std::size_t>(first_line)].music_id = "bgm1";
        lines[static_cast<std::size_t>(second_line)].music_id = "bgm2";
        lines[static_cast<std::size_t>(third_line)].music_id = "bgm1";

        REQUIRE(script_assets(script, user_store) ==
                std::vector<std::string>{"music/bgm1.ogg", "music/bgm2.ogg"});
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("load_scripts parses defensively", "[script]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    const std::string script_dir =
        mano::engine::platform::file::join(user_dir, "scripts/s_1");

    mano::engine::platform::file::make_dir(script_dir);

    write_file(mano::engine::platform::file::join(script_dir, "script.json"),
               R"({
                    "id": "s_1",
                    "name": "intro",
                    "map_id": "m_1",
                    "scenes": [
                        {
                            "name": "hall",
                            "map_scene": -4,
                            "music_id": "legacy_scene_bgm",
                            "lines": [
                                {
                                    "text": "hi",
                                    "music_id": "bgm",
                                    "voice": "v.mp3",
                                    "voice_ready": true,
                                    "actors": [
                                        {"character_id": "c_1", "expression": "smile", "position": 2},
                                        {"character_id": "c_1", "expression": "smile"},
                                        {"character_id": "c_2", "expression": "smile", "position": 9},
                                        {"character_id": "c_3", "expression": "smile"},
                                        {"character_id": "c_4", "expression": "smile"}
                                    ]
                                },
                                "bad line"
                            ]
                        },
                        "bad scene"
                    ]
                })");

    {
        store user_store(user_dir);
        REQUIRE(user_store.scripts().size() == 1);

        const script_document &script = user_store.scripts()[0];
        REQUIRE(script.id == "intro");
        REQUIRE(script.name == "intro");

        REQUIRE(mano::engine::platform::file::exists(
            user_store.path("scripts/intro/script.json")));

        REQUIRE_FALSE(mano::engine::platform::file::exists(
            user_store.path("scripts/s_1")));

        REQUIRE(script.map_id == "m_1");
        REQUIRE(script.scenes.size() == 1);
        REQUIRE(script.scenes[0].name == "hall");
        REQUIRE(script.scenes[0].map_scene == -1);
        REQUIRE(script.scenes[0].lines.size() == 1);
        REQUIRE(script.scenes[0].lines[0].text == "hi");
        REQUIRE(script.scenes[0].lines[0].music_id == "bgm");
        REQUIRE(script.scenes[0].lines[0].voice_ready);
        REQUIRE(script.scenes[0].lines[0].actors.size() == 3);
        REQUIRE(script.scenes[0].lines[0].actors[0].expression == "smile");
        REQUIRE(script.scenes[0].lines[0].actors[0].position == 2);
        REQUIRE(script.scenes[0].lines[0].actors[1].position == 0);
        REQUIRE(script.scenes[0].lines[0].actors[2].position == 2);
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("script creation stays on disk only after save", "[script]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    {
        store user_store(user_dir);
        script_document &created = user_store.script_create("Story");
        REQUIRE(created.id == "Story");
        REQUIRE(created.name == "Story");

        REQUIRE_FALSE(mano::engine::platform::file::exists(
            user_store.script_dir(created) + "/script.json"));

        created.scene_add("hall", 0);
        user_store.script_save(created);

        REQUIRE(mano::engine::platform::file::exists(
            user_store.script_dir(created) + "/script.json"));
    }

    {
        store user_store(user_dir);
        REQUIRE(user_store.scripts().size() == 1);
        REQUIRE(user_store.scripts()[0].id == "Story");
        REQUIRE(user_store.scripts()[0].scenes.size() == 1);
        REQUIRE(user_store.script_delete(0));
        REQUIRE_FALSE(user_store.script_delete(0));
    }

    {
        store user_store(user_dir);
        REQUIRE(user_store.scripts().empty());
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("script line tones round-trip through script.json", "[script]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    {
        store user_store(user_dir);
        script_document &script = user_store.script_create("Story");
        REQUIRE(script.scene_add("hall", 0) == 0);
        REQUIRE(script.line_add(0, "hello") == 0);
        script.scenes[0].lines[0].tone = tts_tone::Fearful;
        REQUIRE(user_store.script_save(script));
    }

    {
        store user_store(user_dir);
        REQUIRE(user_store.scripts().size() == 1);
        REQUIRE(user_store.scripts()[0].scenes.size() == 1);
        REQUIRE(user_store.scripts()[0].scenes[0].lines.size() == 1);

        REQUIRE(user_store.scripts()[0].scenes[0].lines[0].tone ==
                tts_tone::Fearful);
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("script lines without a valid tone load the default tone",
          "[script]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    const std::string script_dir =
        mano::engine::platform::file::join(user_dir, "scripts/s_1");

    mano::engine::platform::file::make_dir(script_dir);

    write_file(mano::engine::platform::file::join(script_dir, "script.json"),
               R"({
                    "id": "s_1",
                    "name": "tones",
                    "scenes": [
                        {
                            "name": "hall",
                            "map_scene": 0,
                            "lines": [
                                {"text": "missing"},
                                {"text": "too high", "tone": 99},
                                {"text": "removed tone", "tone": 7},
                                {"text": "negative", "tone": -1},
                                {"text": "not an integer", "tone": "loud"},
                                {"text": "valid", "tone": 6}
                            ]
                        }
                    ]
                })");

    {
        store user_store(user_dir);
        REQUIRE(user_store.scripts().size() == 1);

        const script_document &script = user_store.scripts()[0];
        REQUIRE(script.scenes.size() == 1);
        REQUIRE(script.scenes[0].lines.size() == 6);
        REQUIRE(script.scenes[0].lines[0].tone == tts_tone::Default);
        REQUIRE(script.scenes[0].lines[1].tone == tts_tone::Default);
        REQUIRE(script.scenes[0].lines[2].tone == tts_tone::Default);
        REQUIRE(script.scenes[0].lines[3].tone == tts_tone::Default);
        REQUIRE(script.scenes[0].lines[4].tone == tts_tone::Default);
        REQUIRE(script.scenes[0].lines[5].tone == tts_tone::Fearful);
    }

    mano::tests::remove_temp_dir(user_dir);
}
