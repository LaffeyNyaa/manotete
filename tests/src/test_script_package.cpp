#include <string>
#include <tuple>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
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

using namespace manotete::game::data;
using manotete::game::script::export_script;
using manotete::game::script::import_script;
using manotete::tests::localized;
using manotete::tests::temp_dir;
using manotete::tests::write_file;
} // namespace

TEST_CASE("a script package round trips and rejects what it cannot place",
          "[script]") {
    SECTION("a script package round trips under the display name") {
        const temp_dir source_temp;
        const temp_dir target_temp;
        const std::string &source_dir = source_temp.path();
        const std::string &target_dir = target_temp.path();
        const std::string package_path = source_dir + "/story.manotetescript";
        const std::string voice_rel = "scripts/Story/voices/s001_l001.ogg";

        {
            store source(source_dir);
            character &actor = source.character_create();
            REQUIRE(character_rename(source, 0, "Yuki").empty());
            actor.expression_add("smile", "characters/Yuki/smile.webp");
            std::ignore = source.character_save(actor);
            map &bound_map = source.map_create();
            REQUIRE(map_rename(source, 0, "Campus").empty());

            bound_map.scene_add("hall",
                                {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});

            bound_map.scenes.at(0).image = "maps/Campus/hall.webp";
            music_track track;
            track.id = "bgm";
            track.rel = "maps/Campus/bgm.ogg";
            bound_map.music_add(track);
            std::ignore = source.map_save(bound_map);

            script_document &script = source.script_create("Story");
            script.map_id = "Campus";
            script.scene_add("hall", 0);
            script.line_add(0, "hello");
            script_line &line = script.scenes.at(0).lines.at(0);
            line.music_id = "bgm";

            line.actors.push_back(
                {.character_id = "Yuki", .expression = "smile"});

            line.voice_ready = true;
            line.voice = voice_rel;
            line.tone = tts_tone::Angry;
            REQUIRE(source.script_save(script));
            write_file(source.path("characters/Yuki/smile.webp"), "sprite");
            write_file(source.path("maps/Campus/hall.webp"), "scene");
            write_file(source.path("maps/Campus/bgm.ogg"), "music");
            write_file(source.path(voice_rel), "voice");
            REQUIRE(export_script(source, script, package_path).ok);

            REQUIRE(export_script(source, source.script_create("故事"),
                                  source_dir + "/故事.manotetescript")
                        .ok);
        }

        store target(target_dir);
        // The blocker makes the target non-empty, so the imported scripts land
        // at the index the assertions below read.
        target.script_create("Blocker");
        std::string imported_id;
        REQUIRE(import_script(target, package_path, imported_id).ok);
        REQUIRE(imported_id == "Story");
        std::string chinese_id;

        REQUIRE(import_script(target, source_dir + "/故事.manotetescript",
                              chinese_id)
                    .ok);

        REQUIRE(chinese_id == "故事");
        REQUIRE(file::exists(target.path(voice_rel)));
        REQUIRE(file::exists(target.path("characters/Yuki/smile.webp")));
        REQUIRE(file::exists(target.path("maps/Campus/bgm.ogg")));
        const script_document &loaded = target.scripts().at(1);
        REQUIRE(loaded.map_id == "Campus");
        REQUIRE(loaded.scenes.at(0).lines.at(0).tone == tts_tone::Angry);

        REQUIRE(loaded.scenes.at(0).lines.at(0).actors.at(0).character_id ==
                "Yuki");
    }

    SECTION("a folded duplicate name is refused before writing") {
        const temp_dir user_temp;
        const std::string &user_dir = user_temp.path();
        const std::string package_path = user_dir + "/story.manotetescript";
        store target(user_dir);
        std::string imported_id;

        {
            store source(user_dir);
            script_document &script = source.script_create("Story");
            script.name = "  Story  ";
            REQUIRE(export_script(source, script, package_path).ok);
        }

        // The folded-case duplicate must exist before the import, so the
        // name-taken refusal fires instead of a clean import.
        target.script_create("sToRy");
        const auto imported = import_script(target, package_path, imported_id);
        REQUIRE_FALSE(imported.ok);
        REQUIRE(imported.error == localized(i18n_keys::scriptErrorNameTaken));
    }

    SECTION("a content URI export cleans up and creates no folders") {
        const temp_dir user_temp;
        const std::string &user_dir = user_temp.path();
        store source(user_dir);
        const script_document &script = source.script_create("Story");
        const auto content_entries = file::entries(".", "content*");
        const auto user_entries = file::entries(user_dir);

        // Windows cannot open the content URI, so the copy failure still has to
        // reach the save error after removing the staged package.
        const auto exported = export_script(
            source, script, "content://manotete.test/export.manotetescript");

        REQUIRE_FALSE(exported.ok);
        REQUIRE(exported.error == localized(i18n_keys::scriptErrorSave));
        REQUIRE(file::entries(user_dir, ".manotete_uri_write_*").empty());
        REQUIRE(file::entries(user_dir) == user_entries);
        REQUIRE(file::entries(".", "content*") == content_entries);
    }

    SECTION("a content URI import leaves no staging file behind") {
        const temp_dir user_temp;
        const std::string &user_dir = user_temp.path();
        store target(user_dir);
        std::string imported_id;
        const auto user_entries = file::entries(user_dir);

        const auto imported = import_script(
            target, "content://manotete.test/missing.manotetescript",
            imported_id);

        REQUIRE_FALSE(imported.ok);

        REQUIRE(imported.error ==
                localized(i18n_keys::scriptErrorInvalidPackage));

        REQUIRE(file::entries(user_dir, ".manotete_uri_read_*").empty());
        REQUIRE(file::entries(user_dir) == user_entries);
    }
}
