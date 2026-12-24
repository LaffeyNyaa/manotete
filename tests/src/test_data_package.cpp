#include <cstddef>
#include <string>
#include <tuple>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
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

using namespace manotete::game::data;
using manotete::tests::localized;
using manotete::tests::temp_dir;
using manotete::tests::write_file;

/// Which stored map the fixture exports: its store directory and display name.
/// Bundled because a store path and a map name are plain strings a call could
/// trade without any type error.
struct level_ref {
    std::string directory;
    std::string name;
};

std::string export_level(const level_ref &spec, const std::string &package) {
    store source(spec.directory);
    map &level = source.map_create();

    REQUIRE(
        store::map_rename(source, source.maps().size() - 1, spec.name).empty());

    level.thumbnail = "maps/" + spec.name + "/thumbnail.webp";
    level.scene_add("hall", {.position = {1.0F, 2.0F, 3.0F}, .yaw = 0.5F});
    level.scenes.at(0).image = "maps/" + spec.name + "/hall.webp";

    level.music_add(music_track{
        .id = "theme",
        .name = "Theme",
        .rel = "maps/" + spec.name + "/music/theme.ogg",
    });

    std::ignore = source.map_save(level);
    write_file(source.path(level.thumbnail), "thumbnail");
    write_file(source.path(level.scenes.at(0).image), "scene");
    write_file(source.path(level.musics.back().rel), "music");
    REQUIRE(package_ops::export_map(source, level, package).ok);
    return package;
}
} // namespace

TEST_CASE("packages round trip, check their kind and refuse a conflict",
          "[package]") {
    const temp_dir source_temp;
    const temp_dir target_temp;
    std::string imported;

    SECTION("a map package carries its scene, music and thumbnail") {
        const std::string &dir = source_temp.path();

        const std::string path =
            export_level({.directory = dir, .name = "Sunset Hall"},
                         dir + "/level.manotetemap");

        const auto probe = package_ops::probe_package(path);
        REQUIRE(probe.info.kind == package_kind::Map);
        store target(target_temp.path());
        REQUIRE(package_ops::import_map(target, path, false, imported).ok);
        REQUIRE(imported == "Sunset Hall");

        REQUIRE(
            file::file_io::exists(target.path("maps/Sunset Hall/hall.webp")));

        REQUIRE(file::file_io::exists(
            target.path("maps/Sunset Hall/music/theme.ogg")));

        REQUIRE_FALSE(
            package_ops::import_character(target, path, false, imported).ok);

        const std::string chinese =
            export_level({.directory = dir, .name = "中文 地图"},
                         dir + "/chinese.manotetemap");

        REQUIRE(package_ops::import_map(target, chinese, false, imported).ok);
        REQUIRE(imported == "中文 地图");

        REQUIRE(file::file_io::exists(
            target.path("maps/中文 地图/thumbnail.webp")));
    }

    SECTION("a character package carries voice and presets") {
        const auto path = source_temp.path() + "/actor.manotetecharacter";
        store source(source_temp.path());
        character &actor = source.character_create();
        REQUIRE(store::character_rename(source, 0, "Alice").empty());
        actor.voice = "characters/Alice/voice.ogg";
        auto *greeting = actor.preset_add();
        greeting->name = "hello";
        greeting->text = "hi";
        greeting->voice = "characters/Alice/presets/hello.ogg";
        std::ignore = source.character_save(actor);
        write_file(source.path(actor.voice), "voice");
        write_file(source.path(actor.presets.at(0).voice), "preset");
        REQUIRE(package_ops::export_character(source, actor, path).ok);

        store target(target_temp.path());

        REQUIRE(
            package_ops::import_character(target, path, false, imported).ok);

        const std::size_t index =
            target.character_reload(imported).value_or(SIZE_MAX);

        const auto &loaded = target.characters().at(index);
        REQUIRE(loaded.voice == "characters/Alice/voice.ogg");

        REQUIRE(loaded.presets.at(0).voice ==
                "characters/Alice/presets/hello.ogg");
    }

    SECTION("import refuses a conflict unless overwrite is asked") {
        const std::string &dir = source_temp.path();

        const std::string path = export_level(
            {.directory = dir, .name = "New Hall"}, dir + "/new.manotetemap");

        store target(target_temp.path());
        target.map_create();
        REQUIRE(store::map_rename(target, 0, "New Hall").empty());
        write_file(target.path("maps/New Hall/orphan.txt"), "orphan");

        const auto refused =
            package_ops::import_map(target, path, false, imported);

        REQUIRE(refused.error == localized(i18n_keys::packageErrorConflict));
        REQUIRE(package_ops::import_map(target, path, true, imported).ok);

        REQUIRE_FALSE(
            file::file_io::exists(target.path("maps/New Hall/orphan.txt")));
    }
}
