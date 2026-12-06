#include "mano/game/script/package.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/archive.h"
#include "mano/engine/platform/file.h"
#include "mano/game/data/model.h"
#include "mano/game/data/rename.h"
#include "mano/game/data/script.h"

#include "mano/tests/test_temp_dir.h"

namespace {

namespace i18n_keys = mano::engine::i18n::key;
namespace file = mano::engine::platform::file;

using json = nlohmann::ordered_json;
using mano::engine::platform::archive::entry;
using mano::game::data::character;
using mano::game::data::map;
using mano::game::data::music_track;
using mano::game::data::script_actor;
using mano::game::data::script_document;
using mano::game::data::script_line;
using mano::game::data::store;
using mano::game::data::tts_tone;
using mano::game::script::export_script;
using mano::game::script::import_script;

std::string localized(std::string_view key) {
    return std::string(mano::engine::i18n::tr(key));
}

/** The localized text of `key` with `name` filled into its `%s`. */
std::string message_named(std::string_view key, const std::string &name) {
    std::string text = localized(key);
    const std::size_t placeholder = text.find("%s");

    if (placeholder == std::string::npos) {
        return text;
    }

    text.replace(placeholder, 2, name);
    return text;
}

void write_asset(const std::string &path, const std::string &text) {
    const std::size_t slash = path.find_last_of("/\\");

    const std::string parent =
        slash == std::string::npos ? std::string() : path.substr(0, slash);

    if (!parent.empty() && !file::exists(parent)) {
        REQUIRE(file::make_dir(parent));
    }

    REQUIRE(file::write_text(path, text));
}

std::vector<std::uint8_t> to_bytes(const std::string &text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

void write_package(
    const std::string &path, const json &manifest,
    const std::vector<std::pair<std::string, std::string>> &assets) {
    std::vector<entry> entries;
    entries.push_back({"manifest.json", to_bytes(manifest.dump(4))});

    for (const auto &asset : assets) {
        entries.push_back({"assets/" + asset.first, to_bytes(asset.second)});
    }

    REQUIRE(mano::engine::platform::archive::write(path, entries));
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
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();
    const std::string package_path = source_dir + "/story.manoscript";

    const std::string voice_rel = "scripts/Story/voices/s001_l001.mp3";

    {
        store source(source_dir);

        character &actor_character = source.character_create();
        REQUIRE(mano::game::data::character_rename(source, 0, "Yuki").empty());

        actor_character.expression_add("smile", "characters/Yuki/smile.webp");
        source.character_save(actor_character);

        map &bound_map = source.map_create();
        REQUIRE(mano::game::data::map_rename(source, 0, "Campus").empty());

        bound_map.scene_add("hall", 0.0f, 0.0f, 0.0f, 0.0f);
        bound_map.scenes[0].image = "maps/Campus/hall.webp";

        music_track track;
        track.id = "bgm";
        track.rel = "maps/Campus/bgm.ogg";
        bound_map.music_add(track);
        source.map_save(bound_map);

        script_document &script = source.script_create("Story");
        script.map_id = "Campus";

        const int scene_index = script.scene_add("hall", 0);

        const int line_index =
            script.line_add(static_cast<std::size_t>(scene_index), "hello");

        script_line &line = script.scenes[static_cast<std::size_t>(scene_index)]
                                .lines[static_cast<std::size_t>(line_index)];

        line.music_id = "bgm";

        script_actor actor;
        actor.character_id = "Yuki";
        actor.expression = "smile";
        line.actors.push_back(actor);
        line.voice_ready = true;
        line.voice = voice_rel;
        line.tone = tts_tone::Angry;
        source.script_save(script);

        write_asset(source.path("characters/Yuki/smile.webp"), "sprite");
        write_asset(source.path("maps/Campus/hall.webp"), "scene");
        write_asset(source.path("maps/Campus/bgm.ogg"), "music");
        write_asset(source.path(voice_rel), "voice");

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

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}

TEST_CASE("script packages with Chinese names round trip", "[script]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();
    const std::string package_path = source_dir + "/中文剧本.manoscript";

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

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}

TEST_CASE("script import rejects duplicate names before writing files",
          "[script]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();
    const std::string package_path = source_dir + "/story.manoscript";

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

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}

TEST_CASE("script import validates package names", "[script]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const std::string package_path = user_dir + "/story.manoscript";

    auto make_manifest = [](const std::string &name,
                            const std::string &map_name) {
        json script_json;
        script_json["id"] = "script_001";
        script_json["name"] = name;
        script_json["map_id"] = "map_001";
        script_json["scenes"] = json::array();

        json map_json;
        map_json["id"] = "map_001";
        map_json["name"] = map_name;

        json manifest;
        manifest["version"] = 1;
        manifest["script"] = script_json;
        manifest["map"] = map_json;
        manifest["assets"] = json::array();
        return manifest;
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

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("legacy script packages import under the display name", "[script]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const std::string package_path = user_dir + "/legacy.manoscript";

    json line;
    line["text"] = "hello";
    line["speaker"] = "";
    line["spoken_text"] = "";
    line["voice"] = "scripts/script_001/voices/s001_l001.mp3";
    line["voice_ready"] = true;
    line["music_id"] = "theme";
    line["actors"] = json::array();

    json scene;
    scene["name"] = "hall";
    scene["map_scene"] = 0;
    scene["lines"] = json::array({line});

    json script_json;
    script_json["id"] = "script_001";
    script_json["name"] = "Old Story";
    script_json["map_id"] = "map_001";
    script_json["scenes"] = json::array({scene});

    json map_json;
    map_json["id"] = "map_001";
    map_json["name"] = "Campus";

    json manifest;
    manifest["version"] = 1;
    manifest["script"] = script_json;
    manifest["map"] = map_json;

    manifest["assets"] = json::array(
        {"scripts/script_001/voices/s001_l001.mp3", "maps/map_001/hall.webp"});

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

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("import rejects an invalid package", "[script]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const std::string package_path = user_dir + "/bad.manoscript";

    write_asset(package_path, "not a zip");

    {
        store user_store(user_dir);
        std::string imported_id;

        const auto result =
            import_script(user_store, package_path, imported_id);

        REQUIRE_FALSE(result.ok);
        REQUIRE_FALSE(result.error.empty());
        REQUIRE(imported_id.empty());
        REQUIRE(user_store.scripts().empty());
    }

    mano::tests::remove_temp_dir(user_dir);
}
