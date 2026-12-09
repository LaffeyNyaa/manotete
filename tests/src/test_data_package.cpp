#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/archive.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/rename.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_temp_dir.h"

namespace {

namespace file = manotete::engine::platform::file;
namespace i18n_keys = manotete::engine::i18n::key;

using json = nlohmann::ordered_json;
using manotete::game::data::character;
using manotete::game::data::character_rename;
using manotete::game::data::export_character;
using manotete::game::data::export_map;
using manotete::game::data::import_character;
using manotete::game::data::import_map;
using manotete::game::data::map;
using manotete::game::data::map_rename;
using manotete::game::data::music_track;
using manotete::game::data::package_kind;
using manotete::game::data::probe_package;
using manotete::game::data::store;
using manotete::tests::localized;
using manotete::tests::temp_dir;
using manotete::tests::to_bytes;
using manotete::tests::write_file;

std::string make_map_package(const std::string &directory,
                             const std::string &name,
                             const std::string &thumbnail) {
    const std::string path = directory + "/level.manotetemap";
    store source(directory);
    map &level = source.map_create();
    REQUIRE(map_rename(source, 0, name).empty());
    level.thumbnail = "maps/" + name + "/thumbnail.webp";
    source.map_save(level);
    write_file(source.path(level.thumbnail), thumbnail);
    REQUIRE(export_map(source, level, path).ok);
    return path;
}

} // namespace

TEST_CASE("map packages round trip and reload", "[package]") {
    const temp_dir source_temp;
    const std::string &source_dir = source_temp.path();
    const temp_dir target_temp;
    const std::string &target_dir = target_temp.path();
    const std::string package_path = source_dir + "/level.manotetemap";

    {
        store source(source_dir);
        map &level = source.map_create();
        REQUIRE(map_rename(source, 0, "Sunset Hall").empty());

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
        write_file(source.path(level.thumbnail), "thumbnail");
        write_file(source.path(level.scenes[0].image), "scene");
        write_file(source.path(track.rel), "music");

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);
        REQUIRE(exported.error.empty());
        REQUIRE(file::exists(package_path));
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

        REQUIRE(file::exists(target.path("maps/Sunset Hall/map.json")));

        REQUIRE(file::exists(target.path("maps/Sunset Hall/thumbnail.webp")));

        REQUIRE(file::exists(target.path("maps/Sunset Hall/hall.webp")));

        REQUIRE(file::exists(target.path("maps/Sunset Hall/music/theme.ogg")));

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
}

TEST_CASE("map packages with Chinese names round trip", "[package]") {
    const temp_dir source_temp;
    const std::string &source_dir = source_temp.path();
    const temp_dir target_temp;
    const std::string &target_dir = target_temp.path();
    const temp_dir export_temp;
    const std::string &export_dir = export_temp.path();
    const std::string chinese_dir = export_dir + "/中文地图";
    const std::string package_path = chinese_dir + "/地图包.manotetemap";

    {
        store source(source_dir);
        map &level = source.map_create();
        REQUIRE(map_rename(source, 0, "中文地图").empty());
        level.thumbnail = "maps/中文地图/thumbnail.webp";

        source.map_save(level);
        write_file(source.path(level.thumbnail), "thumbnail");

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);
        REQUIRE(exported.error.empty());
        REQUIRE(file::exists(package_path));

        const auto probed = probe_package(package_path);
        REQUIRE(probed.ok);
        REQUIRE(probed.info.id == "中文地图");
        REQUIRE(probed.info.name == "中文地图");
    }

    {
        std::size_t count = 0;

        for (const auto &item : std::filesystem::directory_iterator(
                 manotete::engine::platform::file::native_path(chinese_dir))) {
            ++count;

            REQUIRE(item.path().filename() ==
                    manotete::engine::platform::file::native_path(
                        "地图包.manotetemap"));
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

        REQUIRE(file::exists(target.path("maps/中文地图/map.json")));

        REQUIRE(file::exists(target.path("maps/中文地图/thumbnail.webp")));

        const std::size_t index = target.map_reload(imported_id);
        REQUIRE(index != SIZE_MAX);
        REQUIRE(target.maps()[index].name == "中文地图");
    }
}

TEST_CASE("character packages round trip and reload", "[package]") {
    const temp_dir source_temp;
    const std::string &source_dir = source_temp.path();
    const temp_dir target_temp;
    const std::string &target_dir = target_temp.path();
    const std::string package_path = source_dir + "/actor.manotetecharacter";

    {
        store source(source_dir);
        character &actor = source.character_create();
        REQUIRE(character_rename(source, 0, "Alice").empty());

        actor.voice = "characters/Alice/voice.mp3";
        actor.persona = "爱丽丝的设定：\n第一行。\nSecond line.";
        actor.expression_add("smile", "characters/Alice/smile.webp");

        manotete::game::data::preset *greeting = actor.preset_add();
        REQUIRE(greeting != nullptr);
        greeting->name = "hello";
        greeting->text = "Hi there.";
        greeting->voice = "characters/Alice/presets/hello.mp3";
        manotete::game::data::preset *farewell = actor.preset_add();
        REQUIRE(farewell != nullptr);
        farewell->name = "bye";
        farewell->text = "See you.";

        source.character_save(actor);

        write_file(source.path(actor.voice), "voice");
        write_file(source.path(actor.expressions[0].sprite), "sprite");
        write_file(source.path(actor.presets[0].voice), "preset voice");

        const auto exported = export_character(source, actor, package_path);
        REQUIRE(exported.ok);
        REQUIRE(exported.error.empty());
        REQUIRE(file::exists(package_path));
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

        const std::string base = "characters/Alice";

        for (const char *name : {"character.json", "voice.mp3", "smile.webp",
                                 "presets/hello.mp3"}) {
            REQUIRE(file::exists(target.path(base + "/" + name)));
        }

        const std::size_t index = target.character_reload(imported_id);
        REQUIRE(index != SIZE_MAX);
        const character &loaded = target.characters()[index];
        REQUIRE(loaded.name == "Alice");
        REQUIRE(loaded.id == "Alice");
        REQUIRE(loaded.voice == "characters/Alice/voice.mp3");
        REQUIRE(loaded.persona == "爱丽丝的设定：\n第一行。\nSecond line.");
        REQUIRE(loaded.expressions.size() == 1);
        REQUIRE(loaded.expressions[0].name == "smile");
        REQUIRE(loaded.presets.size() == 2);
        REQUIRE(loaded.presets[0].name == "hello");
        REQUIRE(loaded.presets[0].text == "Hi there.");
        REQUIRE(loaded.presets[0].voice == base + "/presets/hello.mp3");
        REQUIRE(loaded.presets[1].name == "bye");
        REQUIRE(loaded.presets[1].voice.empty());

        REQUIRE(target.character_reload("missing_character") == SIZE_MAX);
    }

    {
        store reopened(target_dir);
        REQUIRE(reopened.characters().size() == 1);
        REQUIRE(reopened.characters()[0].name == "Alice");
        REQUIRE(reopened.characters()[0].id == "Alice");
    }
}

TEST_CASE("legacy packages import under the display name", "[package]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();
    const std::string package_path = user_dir + "/legacy.manotetecharacter";

    json manifest =
        json::parse(R"({"version":1,"kind":"character","id":"char_001",
        "name":" Old Alice ","assets":["characters/char_001/character.json",
        "characters/char_001/smile.webp","characters/char_001/presets/a.mp3"]})");

    json document = json::parse(R"({"id":"char_001","name":"Old Alice",
        "expressions":[{"name":"smile","sprite":"characters/char_001/smile.webp"}],
        "presets":[{"name":"hello","text":"Hi.","voice":"characters/char_001/presets/a.mp3"}]})");

    const std::string text = manifest.dump(4);
    const std::string body = document.dump(4);

    REQUIRE(manotete::engine::platform::archive::write(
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

        REQUIRE(
            file::exists(target.path("characters/Old Alice/character.json")));

        REQUIRE(file::exists(target.path("characters/Old Alice/smile.webp")));

        REQUIRE(
            file::exists(target.path("characters/Old Alice/presets/a.mp3")));

        REQUIRE_FALSE(file::exists(target.path("characters/char_001")));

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
}

TEST_CASE("package import refuses conflicts without overwrite", "[package]") {
    const temp_dir source_temp;
    const std::string &source_dir = source_temp.path();
    const temp_dir target_temp;
    const std::string &target_dir = target_temp.path();

    const std::string package_path =
        make_map_package(source_dir, "New Hall", "thumbnail");

    {
        store target(target_dir);
        target.map_create();
        REQUIRE(map_rename(target, 0, "New Hall").empty());

        const std::string orphan = "maps/New Hall/orphan.txt";
        write_file(target.path(orphan), "orphan");

        std::string imported_id;

        const auto imported =
            import_map(target, package_path, false, imported_id);

        REQUIRE_FALSE(imported.ok);

        REQUIRE(imported.error == localized(i18n_keys::packageErrorConflict));

        REQUIRE(imported_id.empty());
        REQUIRE(file::exists(target.path(orphan)));
    }
}

TEST_CASE("overwrite cleans orphan files in the entity directory",
          "[package]") {
    const temp_dir source_temp;
    const std::string &source_dir = source_temp.path();
    const temp_dir target_temp;
    const std::string &target_dir = target_temp.path();

    const std::string package_path =
        make_map_package(source_dir, "Replacement", "new thumbnail");

    {
        store target(target_dir);
        target.map_create();

        REQUIRE(map_rename(target, 0, "Replacement").empty());

        const std::string orphan = "maps/Replacement/orphan.txt";
        write_file(target.path(orphan), "orphan");
        REQUIRE(file::exists(target.path(orphan)));

        std::string imported_id;

        const auto imported =
            import_map(target, package_path, true, imported_id);

        REQUIRE(imported.ok);
        REQUIRE(imported_id == "Replacement");

        REQUIRE_FALSE(file::exists(target.path(orphan)));

        REQUIRE(file::exists(target.path("maps/Replacement/map.json")));

        REQUIRE(file::exists(target.path("maps/Replacement/thumbnail.webp")));

        const std::size_t index = target.map_reload(imported_id);
        REQUIRE(index != SIZE_MAX);
        REQUIRE(target.maps()[index].name == "Replacement");
        REQUIRE(target.maps().size() == 1);
    }
}

TEST_CASE("package kind must match the import target", "[package]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();
    const std::string map_package = user_dir + "/level.manotetemap";
    const std::string character_package = user_dir + "/actor.manotetecharacter";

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
}

TEST_CASE("package import rejects traversal asset paths", "[package]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();
    const std::string package_path = user_dir + "/evil.manotetemap";

    json manifest = json::parse(
        R"({"version":1,"kind":"map","id":"map_001","name":"Evil","assets":["maps/map_001/../evil.txt"]})");

    const std::string text = manifest.dump(4);

    REQUIRE(manotete::engine::platform::archive::write(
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

        REQUIRE_FALSE(file::exists(target.path("maps/map_001")));

        REQUIRE_FALSE(file::exists(target.path("maps/Evil")));
    }
}

TEST_CASE("export creates nested directories and replaces existing packages",
          "[package]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();

    const std::string nested = user_dir + "/fresh/nested/deep";
    const std::string package_path = nested + "/level.manotetemap";

    {
        store source(user_dir);
        map &level = source.map_create();
        REQUIRE(map_rename(source, 0, "First").empty());
        level.thumbnail = "maps/First/thumbnail.webp";

        source.map_save(level);
        write_file(source.path(level.thumbnail), "image");

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);
        REQUIRE(file::exists(package_path));

        const auto probed = probe_package(package_path);
        REQUIRE(probed.ok);
        REQUIRE(probed.info.id == "First");
        REQUIRE(probed.info.name == "First");
    }

    {
        store source(user_dir);
        map &level = source.maps()[0];
        REQUIRE(map_rename(source, 0, "Second").empty());

        source.map_save(level);

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);

        const auto probed = probe_package(package_path);
        REQUIRE(probed.ok);
        REQUIRE(probed.info.id == "Second");
        REQUIRE(probed.info.name == "Second");
    }

    for (const auto &item : std::filesystem::directory_iterator(nested)) {
        REQUIRE(item.path().filename().string() == "level.manotetemap");
    }
}
