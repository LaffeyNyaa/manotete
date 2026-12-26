#include <algorithm>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_snapshot.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace data = manotete::game::data;
namespace file = manotete::engine::platform::file;

using manotete::tests::temp_dir;
using manotete::tests::write_file;

/// Builds one script bound to a map with one speaking character and captures
/// it, so every section starts from the same snapshot on disk.
/// @throws std::bad_alloc when allocating state or buffers.
data::script_document &make_captured(data::store &store) {
    data::character &actor = store.character_create();
    REQUIRE(data::store::character_rename(store, 0, "Yuki").empty());
    actor.expression_add("smile", "characters/Yuki/smile.webp");
    actor.expression_add("laugh", "characters/Yuki/laugh.webp");
    std::ignore = store.character_save(actor);
    write_file(store.path("characters/Yuki/smile.webp"), "smile");
    write_file(store.path("characters/Yuki/laugh.webp"), "laugh");

    data::map &bound_map = store.map_create();
    REQUIRE(data::store::map_rename(store, 0, "Campus").empty());

    bound_map.scene_add("hall", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});

    bound_map.scenes.at(0).image = "maps/Campus/hall.webp";
    write_file(store.path("maps/Campus/hall.webp"), "hall");

    data::script_document &script = store.script_create("Story");
    script.map_id = "Campus";
    script.scene_add("hall", 0);
    script.line_add(0, "hello");

    data::script_line &line = script.scenes.at(0).lines.at(0);
    line.speaker = "Yuki";

    line.actors.push_back({.character_id = "Yuki", .expression = "smile"});

    REQUIRE(store.script_save(script));
    return script;
}

const data::expression *find_expression(const data::character &entry,
                                        std::string_view name) {
    const auto found = std::ranges::find_if(
        entry.expressions,
        [name](const data::expression &item) { return item.name == name; });

    return found != entry.expressions.end() ? &*found : nullptr;
}
} // namespace

TEST_CASE("a script snapshot merges the library without losing entries",
          "[script]") {
    const temp_dir temp;
    data::store store(temp.path());
    data::script_document &script = make_captured(store);

    SECTION("a captured character and map survive a plain save") {
        REQUIRE(store.script_save(script));
        REQUIRE(script.snapshot.characters.size() == 1);
        REQUIRE(script.snapshot.bound_map.has_value());

        REQUIRE(file::file_io::exists(
            store.path("scripts/Story/snapshot/characters/Yuki/smile.webp")));

        REQUIRE(file::file_io::exists(
            store.path("scripts/Story/snapshot/map/hall.webp")));
    }

    SECTION("a locally deleted expression stays selectable and drawn") {
        data::character &actor = store.characters().at(0);
        actor.expression_remove(0);
        std::ignore = store.character_save(actor);

        std::ignore =
            file::file_io::remove(store.path("characters/Yuki/smile.webp"));

        REQUIRE(store.script_save(script));

        REQUIRE(script.snapshot.characters.at(0).expressions.size() == 2);

        REQUIRE(find_expression(script.snapshot.characters.at(0), "smile") !=
                nullptr);

        REQUIRE(file::file_io::exists(
            store.path("scripts/Story/snapshot/characters/Yuki/smile.webp")));
    }

    SECTION("a locally added expression joins the snapshot") {
        data::character &actor = store.characters().at(0);
        actor.expression_add("angry", "characters/Yuki/angry.webp");
        std::ignore = store.character_save(actor);
        write_file(store.path("characters/Yuki/angry.webp"), "angry");

        REQUIRE(store.script_save(script));

        REQUIRE(script.snapshot.characters.at(0).expressions.size() == 3);

        REQUIRE(find_expression(script.snapshot.characters.at(0), "angry") !=
                nullptr);

        REQUIRE(file::file_io::exists(
            store.path("scripts/Story/snapshot/characters/Yuki/angry.webp")));
    }

    SECTION("a locally deleted character keeps its captured copy") {
        REQUIRE(store.character_delete(0));
        REQUIRE(store.script_save(script));
        REQUIRE(script.snapshot.characters.size() == 1);
        REQUIRE(script.snapshot.characters.at(0).id == "Yuki");

        REQUIRE(file::file_io::exists(
            store.path("scripts/Story/snapshot/characters/Yuki/smile.webp")));
    }

    SECTION("a character rename follows the snapshot") {
        REQUIRE(data::store::character_rename(store, 0, "Yumi").empty());

        REQUIRE(script.snapshot.characters.at(0).id == "Yumi");

        REQUIRE(script.snapshot.characters.at(0).expressions.at(0).sprite ==
                "scripts/Story/snapshot/characters/Yumi/smile.webp");

        REQUIRE(file::file_io::exists(
            store.path("scripts/Story/snapshot/characters/Yumi/smile.webp")));

        REQUIRE_FALSE(file::file_io::exists(
            store.path("scripts/Story/snapshot/characters/Yuki/smile.webp")));
    }
}

TEST_CASE("a Chinese-named script snapshot keeps its UTF-8 paths",
          "[script][utf8]") {
    const temp_dir temp;
    data::store store(temp.path());

    data::character &actor = store.character_create();
    REQUIRE(data::store::character_rename(store, 0, "橘雪莉").empty());

    actor.voice = "characters/橘雪莉/voice.mp3";
    REQUIRE(store.character_save(actor));
    write_file(store.path("characters/橘雪莉/voice.mp3"), "voice");

    data::map &bound_map = store.map_create();
    REQUIRE(data::store::map_rename(store, 0, "中文地图").empty());

    bound_map.scene_add("hall", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
    bound_map.scenes.at(0).image = "maps/中文地图/scene_029.webp";
    write_file(store.path("maps/中文地图/scene_029.webp"), "scene");

    data::script_document &script = store.script_create("啊啊啊");
    script.map_id = "中文地图";
    script.scene_add("hall", 0);
    script.line_add(0, "你好");
    script.scenes.at(0).lines.at(0).speaker = "橘雪莉";
    REQUIRE(store.script_save(script));

    REQUIRE(file::file_io::read_text(store.path(
                "scripts/啊啊啊/snapshot/map/scene_029.webp")) == "scene");

    REQUIRE(file::file_io::read_text(store.path(
                "scripts/啊啊啊/snapshot/characters/橘雪莉/voice.mp3")) ==
            "voice");
}
