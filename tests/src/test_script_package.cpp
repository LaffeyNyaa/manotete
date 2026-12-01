#include "mano/game/script/package.h"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"
#include "mano/game/data/model.h"
#include "mano/game/data/script.h"

#include "mano/tests/test_temp_dir.h"

namespace {

using mano::game::data::character;
using mano::game::data::map;
using mano::game::data::music_track;
using mano::game::data::script_actor;
using mano::game::data::script_document;
using mano::game::data::script_line;
using mano::game::data::store;
using mano::game::script::export_script;
using mano::game::script::import_script;

void write_asset(const std::string &path, const std::string &text) {
    const std::size_t slash = path.find_last_of("/\\");

    const std::string parent =
        slash == std::string::npos ? std::string() : path.substr(0, slash);

    if (!parent.empty() && !mano::engine::platform::file::exists(parent)) {
        REQUIRE(mano::engine::platform::file::make_dir(parent));
    }

    REQUIRE(mano::engine::platform::file::write_text(path, text));
}

std::vector<std::string> stored_entries(const store &data) {
    std::vector<std::string> entries;

    for (const std::filesystem::directory_entry &entry :
         std::filesystem::recursive_directory_iterator(data.user_dir())) {
        entries.push_back(
            entry.path().lexically_relative(data.user_dir()).generic_string());
    }

    std::sort(entries.begin(), entries.end());

    return entries;
}

} // namespace

TEST_CASE("script package round trips with collision-safe ids", "[script]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();
    const std::string package_path = source_dir + "/story.manoscript";

    std::string script_id;
    std::string sprite_rel;
    std::string scene_rel;
    std::string music_rel;
    std::string voice_rel;

    {
        store source(source_dir);

        character &actor_character = source.character_create();
        const std::string character_id = actor_character.id;
        actor_character.expression_add("smile", "sprites/smile.webp");

        map &bound_map = source.map_create();
        const std::string map_id = bound_map.id;
        bound_map.scene_add("hall", 0.0f, 0.0f, 0.0f, 0.0f);
        bound_map.scenes[0].image = "scenes/hall.webp";
        music_track track;
        track.id = "bgm";
        track.rel = "music/bgm.ogg";
        bound_map.music_add(track);

        script_document &script = source.script_create();
        script_id = script.id;
        script.map_id = map_id;
        const int scene_index = script.scene_add("hall", 0);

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
        line.voice = "scripts/" + script_id + "/voices/s001_l001.mp3";
        source.script_save(script);

        sprite_rel = "sprites/smile.webp";
        scene_rel = "scenes/hall.webp";
        music_rel = "music/bgm.ogg";
        voice_rel = line.voice;

        write_asset(source.path(sprite_rel), "sprite");
        write_asset(source.path(scene_rel), "scene");
        write_asset(source.path(music_rel), "music");
        write_asset(source.path(voice_rel), "voice");

        const auto exported = export_script(source, script, package_path);
        REQUIRE(exported.ok);
        REQUIRE(exported.error.empty());
        REQUIRE(mano::engine::platform::file::exists(package_path));

        REQUIRE(mano::engine::platform::file::size(package_path).value_or(0) >
                0);
    }

    {
        store target(target_dir);
        script_document &blocker = target.script_create();
        REQUIRE(blocker.id == script_id);
        blocker.name = "Blocker";

        std::string imported_id;
        const auto imported = import_script(target, package_path, imported_id);
        REQUIRE(imported.ok);
        REQUIRE(imported.error.empty());
        REQUIRE(imported_id == "script_002");
        REQUIRE(target.scripts().size() == 2);

        const std::string new_voice = "scripts/script_002/voices/s001_l001.mp3";

        REQUIRE(mano::engine::platform::file::exists(
            target.path("scripts/script_002/script.json")));

        REQUIRE(mano::engine::platform::file::exists(target.path(new_voice)));
        REQUIRE(mano::engine::platform::file::exists(target.path(sprite_rel)));
        REQUIRE(mano::engine::platform::file::exists(target.path(scene_rel)));
        REQUIRE(mano::engine::platform::file::exists(target.path(music_rel)));

        REQUIRE_FALSE(
            mano::engine::platform::file::exists(target.path(voice_rel)));

        const script_document &loaded = target.scripts()[1];
        REQUIRE(loaded.id == "script_002");
        REQUIRE(loaded.map_id.empty() == false);
        REQUIRE(loaded.scenes.size() == 1);
        REQUIRE(loaded.scenes[0].lines[0].voice == new_voice);
        REQUIRE(loaded.scenes[0].lines[0].voice_ready);
        REQUIRE(loaded.scenes[0].lines[0].music_id == "bgm");
        REQUIRE(loaded.scenes[0].lines[0].actors.size() == 1);
    }

    {
        store target(target_dir);
        REQUIRE(target.scripts().size() == 1);
        REQUIRE(target.scripts()[0].id == "script_002");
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
        script_document &script = source.script_create();
        script.name = "中文剧本";
        script.scene_add("hall", 0);
        source.script_save(script);

        const auto exported = export_script(source, script, package_path);
        REQUIRE(exported.ok);
        REQUIRE(exported.error.empty());
        REQUIRE(mano::engine::platform::file::exists(package_path));
    }

    {
        store target(target_dir);
        std::string imported_id;

        const auto imported = import_script(target, package_path, imported_id);
        REQUIRE(imported.ok);
        REQUIRE(imported.error.empty());
        REQUIRE_FALSE(imported_id.empty());

        REQUIRE(mano::engine::platform::file::exists(
            target.path("scripts/" + imported_id + "/script.json")));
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
        script_document &script = source.script_create();
        script.name = "  Story  ";
        script.scene_add("hall", 0);
        source.script_save(script);

        const auto exported = export_script(source, script, package_path);
        REQUIRE(exported.ok);
    }

    {
        store target(target_dir);
        script_document &blocker = target.script_create();
        blocker.name = "sToRy";
        target.script_save(blocker);

        const std::vector<std::string> before = stored_entries(target);
        std::string imported_id;

        const auto imported = import_script(target, package_path, imported_id);

        REQUIRE_FALSE(imported.ok);

        REQUIRE(imported.error ==
                std::string(mano::engine::i18n::tr(
                    mano::engine::i18n::key::scriptErrorNameTaken)));

        REQUIRE(imported_id.empty());
        REQUIRE(target.scripts().size() == 1);
        REQUIRE(stored_entries(target) == before);
    }

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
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
