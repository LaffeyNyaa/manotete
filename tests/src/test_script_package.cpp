#include <algorithm>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/data/script.h"
#include "manotete/game/script/package.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

namespace i18n_keys = manotete::engine::i18n::key;
namespace file = manotete::engine::platform::file;

using json = nlohmann::ordered_json;
using manotete::engine::platform::archive::entry;
using manotete::game::data::character;
using manotete::game::data::character_rename;
using manotete::game::data::map;
using manotete::game::data::map_rename;
using manotete::game::data::music_track;
using manotete::game::data::script_document;
using manotete::game::data::script_line;
using manotete::game::data::store;
using manotete::game::data::tts_tone;
using manotete::game::script::export_script;
using manotete::game::script::import_script;
using manotete::tests::localized;
using manotete::tests::message_named;
using manotete::tests::temp_dir;
using manotete::tests::to_bytes;
using manotete::tests::write_file;

void write_package(
    const std::string &path, const json &manifest,
    const std::vector<std::pair<std::string, std::string>> &assets) {
    std::vector<entry> entries;
    entries.push_back({"manifest.json", to_bytes(manifest.dump(4))});

    for (const auto &asset : assets) {
        entries.push_back({"assets/" + asset.first, to_bytes(asset.second)});
    }

    REQUIRE(manotete::engine::platform::archive::write(path, entries));
}

std::vector<std::string> stored_entries(const store &data) {
    std::vector<std::string> entries;

    for (const std::filesystem::directory_entry &item :
         std::filesystem::recursive_directory_iterator(
             file::native_path(data.user_dir()))) {
        entries.push_back(
            item.path()
                .lexically_relative(file::native_path(data.user_dir()))
                .generic_string());
    }

    std::sort(entries.begin(), entries.end());
    return entries;
}

} // namespace

TEST_CASE("script package round trips under the display name", "[script]") {
    const temp_dir source_temp;
    const std::string &source_dir = source_temp.path();
    const temp_dir target_temp;
    const std::string &target_dir = target_temp.path();
    const std::string package_path = source_dir + "/story.manotetescript";

    const std::string voice_rel = "scripts/Story/voices/s001_l001.mp3";

    {
        store source(source_dir);

        character &actor_character = source.character_create();
        REQUIRE(character_rename(source, 0, "Yuki").empty());

        actor_character.expression_add("smile", "characters/Yuki/smile.webp");
        source.character_save(actor_character);

        map &bound_map = source.map_create();
        REQUIRE(map_rename(source, 0, "Campus").empty());

        bound_map.scene_add("hall", 0.0f, 0.0f, 0.0f, 0.0f);
        bound_map.scenes[0].image = "maps/Campus/hall.webp";

        music_track track;
        track.id = "bgm";
        track.rel = "maps/Campus/bgm.ogg";
        bound_map.music_add(track);
        source.map_save(bound_map);

        script_document &script = source.script_create("Story");
        script.map_id = "Campus";

        REQUIRE(script.scene_add("hall", 0) == 0);
        REQUIRE(script.line_add(0, "hello") == 0);
        script_line &line = script.scenes[0].lines[0];
        line.music_id = "bgm";
        line.actors.push_back({"Yuki", "smile"});
        line.voice_ready = true;
        line.voice = voice_rel;
        line.tone = tts_tone::Angry;
        source.script_save(script);

        write_file(source.path("characters/Yuki/smile.webp"), "sprite");
        write_file(source.path("maps/Campus/hall.webp"), "scene");
        write_file(source.path("maps/Campus/bgm.ogg"), "music");
        write_file(source.path(voice_rel), "voice");

        const auto exported = export_script(source, script, package_path);
        REQUIRE(exported.ok);
        REQUIRE(exported.error.empty());
        REQUIRE(file::exists(package_path));
        REQUIRE(file::size(package_path).value_or(0) > 0);
    }

    {
        store target(target_dir);
        script_document &blocker = target.script_create("Blocker");
        REQUIRE(target.script_save(blocker));

        std::string imported_id;
        const auto imported = import_script(target, package_path, imported_id);
        REQUIRE(imported.ok);
        REQUIRE(imported.error.empty());
        REQUIRE(imported_id == "Story");
        REQUIRE(target.scripts().size() == 2);

        REQUIRE(file::exists(target.path("scripts/Story/script.json")));
        REQUIRE(file::exists(target.path(voice_rel)));
        REQUIRE(file::exists(target.path("characters/Yuki/smile.webp")));
        REQUIRE(file::exists(target.path("maps/Campus/hall.webp")));
        REQUIRE(file::exists(target.path("maps/Campus/bgm.ogg")));

        const script_document &loaded = target.scripts()[1];
        REQUIRE(loaded.id == "Story");
        REQUIRE(loaded.name == "Story");
        REQUIRE(loaded.map_id == "Campus");
        REQUIRE(loaded.scenes.size() == 1);
        REQUIRE(loaded.scenes[0].lines[0].voice == voice_rel);
        REQUIRE(loaded.scenes[0].lines[0].voice_ready);
        REQUIRE(loaded.scenes[0].lines[0].tone == tts_tone::Angry);
        REQUIRE(loaded.scenes[0].lines[0].music_id == "bgm");
        REQUIRE(loaded.scenes[0].lines[0].actors.size() == 1);
        REQUIRE(loaded.scenes[0].lines[0].actors[0].character_id == "Yuki");
    }

    {
        store reopened(target_dir);
        REQUIRE(reopened.scripts().size() == 2);
        REQUIRE(reopened.scripts()[0].id == "Blocker");
        REQUIRE(reopened.scripts()[1].id == "Story");
    }
}

TEST_CASE("script packages with Chinese names round trip", "[script]") {
    const temp_dir source_temp;
    const std::string &source_dir = source_temp.path();
    const temp_dir target_temp;
    const std::string &target_dir = target_temp.path();
    const std::string package_path = source_dir + "/中文剧本.manotetescript";

    {
        store source(source_dir);
        script_document &script = source.script_create("中文剧本");
        script.scene_add("hall", 0);
        source.script_save(script);

        const auto exported = export_script(source, script, package_path);
        REQUIRE(exported.ok);
        REQUIRE(exported.error.empty());
        REQUIRE(file::exists(package_path));
    }

    {
        store target(target_dir);
        std::string imported_id;

        const auto imported = import_script(target, package_path, imported_id);
        REQUIRE(imported.ok);
        REQUIRE(imported.error.empty());
        REQUIRE(imported_id == "中文剧本");
        REQUIRE(target.scripts().size() == 1);
        REQUIRE(target.scripts()[0].id == "中文剧本");
        REQUIRE(target.scripts()[0].name == "中文剧本");

        REQUIRE(file::exists(target.path("scripts/中文剧本/script.json")));
    }
}

TEST_CASE("script import rejects duplicate names before writing files",
          "[script]") {
    const temp_dir source_temp;
    const std::string &source_dir = source_temp.path();
    const temp_dir target_temp;
    const std::string &target_dir = target_temp.path();
    const std::string package_path = source_dir + "/story.manotetescript";

    {
        store source(source_dir);
        script_document &script = source.script_create("Story");
        script.name = "  Story  ";
        script.scene_add("hall", 0);

        const auto exported = export_script(source, script, package_path);
        REQUIRE(exported.ok);
    }

    {
        store target(target_dir);
        script_document &blocker = target.script_create("sToRy");
        REQUIRE(target.script_save(blocker));

        const std::vector<std::string> before = stored_entries(target);
        std::string imported_id;

        const auto imported = import_script(target, package_path, imported_id);

        REQUIRE_FALSE(imported.ok);

        REQUIRE(imported.error == localized(i18n_keys::scriptErrorNameTaken));

        REQUIRE(imported_id.empty());
        REQUIRE(target.scripts().size() == 1);
        REQUIRE(stored_entries(target) == before);
    }
}

TEST_CASE("script import validates package names", "[script]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();
    const std::string package_path = user_dir + "/story.manotetescript";

    auto make_manifest = [](const std::string &name,
                            const std::string &map_name) {
        return json::parse(
            "{\"version\":1,\"script\":{\"id\":\"script_001\",\"name\":\"" +
            name +
            "\",\"map_id\":\"map_001\",\"scenes\":[]},\"map\":{\"id\":"
            "\"map_001\",\"name\":\"" +
            map_name + "\"},\"assets\":[]}");
    };

    store target(user_dir);
    std::string imported_id;

    SECTION("an empty name is rejected") {
        write_package(package_path, make_manifest("   ", "Campus"), {});

        const auto imported = import_script(target, package_path, imported_id);

        REQUIRE_FALSE(imported.ok);
        REQUIRE(imported.error == localized(i18n_keys::errNameEmpty));
        REQUIRE(imported_id.empty());
        REQUIRE(target.scripts().empty());
    }

    SECTION("an unusable script name is rejected") {
        write_package(package_path, make_manifest("a/b", "Campus"), {});

        const auto imported = import_script(target, package_path, imported_id);

        REQUIRE_FALSE(imported.ok);

        REQUIRE(imported.error ==
                message_named(i18n_keys::packageErrorName, "a/b"));

        REQUIRE(imported_id.empty());
        REQUIRE(target.scripts().empty());
    }

    SECTION("an unusable map name is rejected before writing") {
        write_package(package_path, make_manifest("Story", "../evil"), {});

        const auto imported = import_script(target, package_path, imported_id);

        REQUIRE_FALSE(imported.ok);

        REQUIRE(imported.error ==
                message_named(i18n_keys::packageErrorName, "../evil"));

        REQUIRE(imported_id.empty());
        REQUIRE(target.scripts().empty());
        REQUIRE_FALSE(file::exists(target.path("scripts/Story")));
    }

    SECTION("a non-archive package is rejected") {
        write_file(package_path, "not a zip");

        const auto result = import_script(target, package_path, imported_id);

        REQUIRE_FALSE(result.ok);
        REQUIRE_FALSE(result.error.empty());
        REQUIRE(imported_id.empty());
        REQUIRE(target.scripts().empty());
    }
}

TEST_CASE("legacy script packages import under the display name", "[script]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();
    const std::string package_path = user_dir + "/legacy.manotetescript";

    json manifest = json::parse(
        R"({"version":1,"script":{"id":"script_001","name":"Old Story","map_id":"map_001","scenes":[{"name":"hall","map_scene":0,"lines":[{"text":"hello","speaker":"","spoken_text":"","voice":"scripts/script_001/voices/s001_l001.mp3","voice_ready":true,"music_id":"theme","actors":[]}]}]},"map":{"id":"map_001","name":"Campus"},"assets":["scripts/script_001/voices/s001_l001.mp3","maps/map_001/hall.webp"]})");

    write_package(package_path, manifest,
                  {{"scripts/script_001/voices/s001_l001.mp3", "voice"},
                   {"maps/map_001/hall.webp", "scene"}});

    store target(user_dir);
    std::string imported_id;

    const auto imported = import_script(target, package_path, imported_id);

    REQUIRE(imported.ok);
    REQUIRE(imported.error.empty());
    REQUIRE(imported_id == "Old Story");
    REQUIRE(target.scripts().size() == 1);

    const std::string voice_rel = "scripts/Old Story/voices/s001_l001.mp3";

    REQUIRE(file::exists(target.path("scripts/Old Story/script.json")));
    REQUIRE(file::exists(target.path(voice_rel)));
    REQUIRE(file::exists(target.path("maps/Campus/hall.webp")));
    REQUIRE_FALSE(file::exists(target.path("scripts/script_001")));
    REQUIRE_FALSE(file::exists(target.path("maps/map_001")));

    const script_document &loaded = target.scripts()[0];
    REQUIRE(loaded.id == "Old Story");
    REQUIRE(loaded.name == "Old Story");
    REQUIRE(loaded.map_id == "Campus");
    REQUIRE(loaded.scenes.size() == 1);
    REQUIRE(loaded.scenes[0].lines[0].voice == voice_rel);
    REQUIRE(loaded.scenes[0].lines[0].voice_ready);
    REQUIRE(loaded.scenes[0].lines[0].music_id == "theme");
}
