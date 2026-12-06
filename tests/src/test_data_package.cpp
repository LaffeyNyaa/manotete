#include "mano/game/data/package.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/archive.h"
#include "mano/engine/platform/file.h"
#include "mano/game/data/model.h"
#include "mano/game/data/rename.h"

#include "mano/tests/test_temp_dir.h"

namespace {

namespace i18n_keys = mano::engine::i18n::key;

using json = nlohmann::ordered_json;
using mano::engine::platform::archive::entry;
using mano::game::data::character;
using mano::game::data::export_character;
using mano::game::data::export_map;
using mano::game::data::import_character;
using mano::game::data::import_map;
using mano::game::data::map;
using mano::game::data::music_track;
using mano::game::data::package_kind;
using mano::game::data::probe_package;
using mano::game::data::store;

std::string localized(std::string_view key) {
    return std::string(mano::engine::i18n::tr(key));
}

void write_asset(const std::string &path, const std::string &text) {
    const std::size_t slash = path.find_last_of("/\\");

    const std::string parent =
        slash == std::string::npos ? std::string() : path.substr(0, slash);

    if (!parent.empty() && !mano::engine::platform::file::exists(parent)) {
        REQUIRE(mano::engine::platform::file::make_dir(parent));
    }

    REQUIRE(mano::engine::platform::file::write_text(path, text));
}

std::vector<std::uint8_t> to_bytes(const std::string &text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

} // namespace

TEST_CASE("map packages round trip and reload", "[package]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();
    const std::string package_path = source_dir + "/level.manomap";

    {
        store source(source_dir);
        map &level = source.map_create();
        REQUIRE(mano::game::data::map_rename(source, 0, "Sunset Hall").empty());

        level.thumbnail = "maps/Sunset Hall/thumbnail.webp";

        const int index = level.scene_add("hall", 1.0f, 2.0f, 3.0f, 0.5f);

        level.scenes[static_cast<std::size_t>(index)].image =
            "maps/Sunset Hall/hall.webp";

        music_track track;
        track.id = "theme";
        track.name = "Theme";
        track.rel = "maps/Sunset Hall/music/theme.ogg";
        level.music_add(track);

        source.map_save(level);
        write_asset(source.path(level.thumbnail), "thumbnail");
        write_asset(source.path(level.scenes[0].image), "scene");
        write_asset(source.path(track.rel), "music");

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);
        REQUIRE(exported.error.empty());
        REQUIRE(mano::engine::platform::file::exists(package_path));
    }

    {
        const auto probe = probe_package(package_path);
        REQUIRE(probe.ok);
        REQUIRE(probe.info.kind == package_kind::Map);
        REQUIRE(probe.info.id == "Sunset Hall");
        REQUIRE(probe.info.name == "Sunset Hall");

        store target(target_dir);
        std::string imported_id;

        const auto imported =
            import_map(target, package_path, false, imported_id);

        REQUIRE(imported.ok);
        REQUIRE(imported.error.empty());
        REQUIRE(imported_id == "Sunset Hall");

        REQUIRE(mano::engine::platform::file::exists(
            target.path("maps/Sunset Hall/map.json")));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("maps/Sunset Hall/thumbnail.webp")));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("maps/Sunset Hall/hall.webp")));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("maps/Sunset Hall/music/theme.ogg")));

        const std::size_t index = target.map_reload(imported_id);
        REQUIRE(index != SIZE_MAX);
        REQUIRE(target.maps()[index].name == "Sunset Hall");
        REQUIRE(target.maps()[index].id == "Sunset Hall");

        REQUIRE(target.maps()[index].thumbnail ==
                "maps/Sunset Hall/thumbnail.webp");

        REQUIRE(target.maps()[index].scenes.size() == 1);
        REQUIRE(target.maps()[index].musics.size() == 1);
        REQUIRE(target.map_reload("missing_map") == SIZE_MAX);
    }

    {
        store reopened(target_dir);
        REQUIRE(reopened.maps().size() == 1);
        REQUIRE(reopened.maps()[0].name == "Sunset Hall");
        REQUIRE(reopened.maps()[0].id == "Sunset Hall");
    }

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}

TEST_CASE("map packages with Chinese names round trip", "[package]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();
    const std::string export_dir = mano::tests::make_temp_dir();
    const std::string chinese_dir = export_dir + "/中文地图";
    const std::string package_path = chinese_dir + "/地图包.manomap";

    {
        store source(source_dir);
        map &level = source.map_create();
        REQUIRE(mano::game::data::map_rename(source, 0, "中文地图").empty());
        level.thumbnail = "maps/中文地图/thumbnail.webp";

        source.map_save(level);
        write_asset(source.path(level.thumbnail), "thumbnail");

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);
        REQUIRE(exported.error.empty());
        REQUIRE(mano::engine::platform::file::exists(package_path));

        const auto probed = probe_package(package_path);
        REQUIRE(probed.ok);
        REQUIRE(probed.info.id == "中文地图");
        REQUIRE(probed.info.name == "中文地图");
    }

    {
        std::size_t count = 0;

        for (const auto &item : std::filesystem::directory_iterator(
                 mano::engine::platform::file::native_path(chinese_dir))) {
            ++count;

            REQUIRE(
                item.path().filename() ==
                mano::engine::platform::file::native_path("地图包.manomap"));
        }

        REQUIRE(count == 1);
    }

    {
        store target(target_dir);
        std::string imported_id;

        const auto imported =
            import_map(target, package_path, false, imported_id);

        REQUIRE(imported.ok);
        REQUIRE(imported.error.empty());
        REQUIRE(imported_id == "中文地图");

        REQUIRE(mano::engine::platform::file::exists(
            target.path("maps/中文地图/map.json")));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("maps/中文地图/thumbnail.webp")));

        const std::size_t index = target.map_reload(imported_id);
        REQUIRE(index != SIZE_MAX);
        REQUIRE(target.maps()[index].name == "中文地图");
    }

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
    mano::tests::remove_temp_dir(export_dir);
}

TEST_CASE("character packages round trip and reload", "[package]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();
    const std::string package_path = source_dir + "/actor.manocharacter";

    {
        store source(source_dir);
        character &actor = source.character_create();
        REQUIRE(mano::game::data::character_rename(source, 0, "Alice").empty());

        actor.voice = "characters/Alice/voice.mp3";
        actor.persona = "爱丽丝的设定：\n第一行。\nSecond line.";
        actor.expression_add("smile", "characters/Alice/smile.webp");

        mano::game::data::preset *greeting = actor.preset_add();
        REQUIRE(greeting != nullptr);
        greeting->name = "hello";
        greeting->text = "Hi there.";
        greeting->voice = "characters/Alice/presets/hello.mp3";
        mano::game::data::preset *farewell = actor.preset_add();
        REQUIRE(farewell != nullptr);
        farewell->name = "bye";
        farewell->text = "See you.";

        source.character_save(actor);

        write_asset(source.path(actor.voice), "voice");
        write_asset(source.path(actor.expressions[0].sprite), "sprite");
        write_asset(source.path(actor.presets[0].voice), "preset voice");

        const auto exported = export_character(source, actor, package_path);
        REQUIRE(exported.ok);
        REQUIRE(exported.error.empty());
        REQUIRE(mano::engine::platform::file::exists(package_path));
    }

    {
        const auto probe = probe_package(package_path);
        REQUIRE(probe.ok);
        REQUIRE(probe.info.kind == package_kind::Character);
        REQUIRE(probe.info.id == "Alice");
        REQUIRE(probe.info.name == "Alice");

        store target(target_dir);
        std::string imported_id;

        const auto imported =
            import_character(target, package_path, false, imported_id);

        REQUIRE(imported.ok);
        REQUIRE(imported.error.empty());
        REQUIRE(imported_id == "Alice");

        REQUIRE(mano::engine::platform::file::exists(
            target.path("characters/Alice/character.json")));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("characters/Alice/voice.mp3")));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("characters/Alice/smile.webp")));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("characters/Alice/presets/hello.mp3")));

        const std::size_t index = target.character_reload(imported_id);
        REQUIRE(index != SIZE_MAX);
        REQUIRE(target.characters()[index].name == "Alice");
        REQUIRE(target.characters()[index].id == "Alice");

        REQUIRE(target.characters()[index].voice ==
                "characters/Alice/voice.mp3");

        REQUIRE(target.characters()[index].persona ==
                "爱丽丝的设定：\n第一行。\nSecond line.");

        REQUIRE(target.characters()[index].expressions.size() == 1);
        REQUIRE(target.characters()[index].expressions[0].name == "smile");

        REQUIRE(target.characters()[index].presets.size() == 2);
        REQUIRE(target.characters()[index].presets[0].name == "hello");
        REQUIRE(target.characters()[index].presets[0].text == "Hi there.");

        REQUIRE(target.characters()[index].presets[0].voice ==
                "characters/Alice/presets/hello.mp3");

        REQUIRE(target.characters()[index].presets[1].name == "bye");
        REQUIRE(target.characters()[index].presets[1].voice.empty());

        REQUIRE(target.character_reload("missing_character") == SIZE_MAX);
    }

    {
        store reopened(target_dir);
        REQUIRE(reopened.characters().size() == 1);
        REQUIRE(reopened.characters()[0].name == "Alice");
        REQUIRE(reopened.characters()[0].id == "Alice");
    }

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}

TEST_CASE("legacy packages import under the display name", "[package]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const std::string package_path = user_dir + "/legacy.manocharacter";

    json manifest;
    manifest["version"] = 1;
    manifest["kind"] = "character";
    manifest["id"] = "char_001";
    manifest["name"] = " Old Alice ";

    manifest["assets"] = json::array({"characters/char_001/character.json",
                                      "characters/char_001/smile.webp",
                                      "characters/char_001/presets/a.mp3"});

    json document;
    document["id"] = "char_001";
    document["name"] = "Old Alice";

    json expression;
    expression["name"] = "smile";
    expression["sprite"] = "characters/char_001/smile.webp";
    document["expressions"] = json::array({expression});

    json preset;
    preset["name"] = "hello";
    preset["text"] = "Hi.";
    preset["voice"] = "characters/char_001/presets/a.mp3";
    document["presets"] = json::array({preset});

    const std::string text = manifest.dump(4);
    const std::string body = document.dump(4);

    REQUIRE(mano::engine::platform::archive::write(
        package_path,

        {{"manifest.json", to_bytes(text)},
         {"assets/characters/char_001/character.json", to_bytes(body)},
         {"assets/characters/char_001/smile.webp", to_bytes("sprite")},
         {"assets/characters/char_001/presets/a.mp3", to_bytes("preset")}}));

    {
        store target(user_dir);
        std::string imported_id;

        const auto imported =
            import_character(target, package_path, false, imported_id);

        REQUIRE(imported.ok);
        REQUIRE(imported_id == "Old Alice");

        REQUIRE(mano::engine::platform::file::exists(
            target.path("characters/Old Alice/character.json")));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("characters/Old Alice/smile.webp")));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("characters/Old Alice/presets/a.mp3")));

        REQUIRE_FALSE(mano::engine::platform::file::exists(
            target.path("characters/char_001")));

        const std::size_t index = target.character_reload(imported_id);

        REQUIRE(index != SIZE_MAX);
        REQUIRE(target.characters()[index].id == "Old Alice");
        REQUIRE(target.characters()[index].name == "Old Alice");

        REQUIRE(target.characters()[index].expressions.size() == 1);

        REQUIRE(target.characters()[index].expressions[0].sprite ==
                "characters/Old Alice/smile.webp");

        REQUIRE(target.characters()[index].presets.size() == 1);
        REQUIRE(target.characters()[index].presets[0].name == "hello");

        REQUIRE(target.characters()[index].presets[0].voice ==
                "characters/Old Alice/presets/a.mp3");
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("package import refuses conflicts without overwrite", "[package]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();
    const std::string package_path = source_dir + "/level.manomap";

    {
        store source(source_dir);
        map &level = source.map_create();
        REQUIRE(mano::game::data::map_rename(source, 0, "New Hall").empty());
        level.thumbnail = "maps/New Hall/thumbnail.webp";
        source.map_save(level);
        write_asset(source.path(level.thumbnail), "thumbnail");

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);
    }

    {
        store target(target_dir);
        target.map_create();
        REQUIRE(mano::game::data::map_rename(target, 0, "New Hall").empty());

        const std::string orphan = "maps/New Hall/orphan.txt";
        write_asset(target.path(orphan), "orphan");

        std::string imported_id;

        const auto imported =
            import_map(target, package_path, false, imported_id);

        REQUIRE_FALSE(imported.ok);

        REQUIRE(imported.error == localized(i18n_keys::packageErrorConflict));

        REQUIRE(imported_id.empty());
        REQUIRE(mano::engine::platform::file::exists(target.path(orphan)));
    }

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}

TEST_CASE("overwrite cleans orphan files in the entity directory",
          "[package]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();
    const std::string package_path = source_dir + "/level.manomap";

    {
        store source(source_dir);
        map &level = source.map_create();
        REQUIRE(mano::game::data::map_rename(source, 0, "Replacement").empty());
        level.thumbnail = "maps/Replacement/thumbnail.webp";
        source.map_save(level);
        write_asset(source.path(level.thumbnail), "new thumbnail");

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);
    }

    {
        store target(target_dir);
        target.map_create();

        REQUIRE(mano::game::data::map_rename(target, 0, "Replacement").empty());

        const std::string orphan = "maps/Replacement/orphan.txt";
        write_asset(target.path(orphan), "orphan");
        REQUIRE(mano::engine::platform::file::exists(target.path(orphan)));

        std::string imported_id;

        const auto imported =
            import_map(target, package_path, true, imported_id);

        REQUIRE(imported.ok);
        REQUIRE(imported_id == "Replacement");

        REQUIRE_FALSE(
            mano::engine::platform::file::exists(target.path(orphan)));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("maps/Replacement/map.json")));

        REQUIRE(mano::engine::platform::file::exists(
            target.path("maps/Replacement/thumbnail.webp")));

        const std::size_t index = target.map_reload(imported_id);
        REQUIRE(index != SIZE_MAX);
        REQUIRE(target.maps()[index].name == "Replacement");
        REQUIRE(target.maps().size() == 1);
    }

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}

TEST_CASE("package kind must match the import target", "[package]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const std::string map_package = user_dir + "/level.manomap";
    const std::string character_package = user_dir + "/actor.manocharacter";

    {
        store source(user_dir);
        map &level = source.map_create();
        source.map_save(level);
        character &actor = source.character_create();
        source.character_save(actor);

        REQUIRE(export_map(source, level, map_package).ok);
        REQUIRE(export_character(source, actor, character_package).ok);
    }

    {
        store target(user_dir);
        std::string imported_id;

        const auto wrong_map =
            import_map(target, character_package, false, imported_id);

        REQUIRE_FALSE(wrong_map.ok);

        REQUIRE(wrong_map.error == localized(i18n_keys::packageErrorType));

        REQUIRE(imported_id.empty());

        const auto wrong_character =
            import_character(target, map_package, false, imported_id);

        REQUIRE_FALSE(wrong_character.ok);

        REQUIRE(wrong_character.error ==
                localized(i18n_keys::packageErrorType));

        REQUIRE(imported_id.empty());
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("package import rejects traversal asset paths", "[package]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const std::string package_path = user_dir + "/evil.manomap";

    json manifest;
    manifest["version"] = 1;
    manifest["kind"] = "map";
    manifest["id"] = "map_001";
    manifest["name"] = "Evil";
    manifest["assets"] = json::array({"maps/map_001/../evil.txt"});

    const std::string text = manifest.dump(4);

    REQUIRE(mano::engine::platform::archive::write(
        package_path, {{"manifest.json", to_bytes(text)},
                       {"assets/maps/map_001/../evil.txt", to_bytes("evil")}}));

    {
        store target(user_dir);
        std::string imported_id;

        const auto imported =
            import_map(target, package_path, false, imported_id);

        REQUIRE_FALSE(imported.ok);

        REQUIRE(imported.error == localized(i18n_keys::packageErrorAsset));

        REQUIRE(imported_id.empty());

        REQUIRE_FALSE(
            mano::engine::platform::file::exists(target.path("maps/map_001")));

        REQUIRE_FALSE(
            mano::engine::platform::file::exists(target.path("maps/Evil")));
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("export creates nested directories and replaces existing packages",
          "[package]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    const std::string nested = user_dir + "/fresh/nested/deep";
    const std::string package_path = nested + "/level.manomap";

    {
        store source(user_dir);
        map &level = source.map_create();
        REQUIRE(mano::game::data::map_rename(source, 0, "First").empty());
        level.thumbnail = "maps/First/thumbnail.webp";

        source.map_save(level);
        write_asset(source.path(level.thumbnail), "image");

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);
        REQUIRE(mano::engine::platform::file::exists(package_path));

        const auto probed = probe_package(package_path);
        REQUIRE(probed.ok);
        REQUIRE(probed.info.id == "First");
        REQUIRE(probed.info.name == "First");
    }

    {
        store source(user_dir);
        map &level = source.maps()[0];
        REQUIRE(mano::game::data::map_rename(source, 0, "Second").empty());

        source.map_save(level);

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);

        const auto probed = probe_package(package_path);
        REQUIRE(probed.ok);
        REQUIRE(probed.info.id == "Second");
        REQUIRE(probed.info.name == "Second");
    }

    for (const auto &item : std::filesystem::directory_iterator(nested)) {
        REQUIRE(item.path().filename().string() == "level.manomap");
    }

    mano::tests::remove_temp_dir(user_dir);
}
