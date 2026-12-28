#include <cstddef>
#include <optional>
#include <string>
#include <tuple>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/script/package_parts.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace data = manotete::game::data;
namespace file = manotete::engine::platform::file;
namespace pkg = manotete::game::script;

using manotete::tests::temp_dir;
using manotete::tests::write_file;

std::string script_document_path(const std::string &root,
                                 const std::string &id) {
    return file::join({
        .directory = root,
        .name = "scripts/" + id + "/script.json",
    });
}
} // namespace

TEST_CASE("script scene echo is a stored snapshot", "[script][echo]") {
    SECTION("pure echo helpers decide from the stored snapshot") {
        data::script_scene_entry entry;
        REQUIRE_FALSE(data::script_scene_echo(entry));

        entry.indoor_echo = true;
        REQUIRE_FALSE(data::script_scene_echo(entry));

        entry.map_scene = 0;
        REQUIRE(data::script_scene_echo(entry));

        entry.indoor_echo = false;
        REQUIRE_FALSE(data::script_scene_echo(entry));

        data::map level;
        level.scene_add("hall", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
        level.scenes.at(0).indoor_echo = true;
        REQUIRE(data::map_scene_echo(&level, 0));
        REQUIRE_FALSE(data::map_scene_echo(&level, 1));
        REQUIRE_FALSE(data::map_scene_echo(&level, std::nullopt));
        REQUIRE_FALSE(data::map_scene_echo(nullptr, 0));
    }

    SECTION("a script and its package round trip indoor_echo") {
        const temp_dir temp;
        data::store user_store(temp.path());
        data::map &level = user_store.map_create();
        level.scene_add("hall", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
        level.scenes.at(0).indoor_echo = true;
        level.scene_add("roof", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
        std::ignore = user_store.map_save(level);

        data::script_document &script = user_store.script_create("Story");
        script.map_id = level.id;
        REQUIRE(script.scene_add("hall", 0) == 0);
        REQUIRE(script.scene_add("roof", 1) == 1);
        script.scenes.at(0).indoor_echo = true;
        REQUIRE(script.line_add(0, "hello"));
        REQUIRE(user_store.script_save(script));

        const pkg::json encoded = pkg::script_to_json(script);
        REQUIRE(encoded.at("scenes").at(0).at("indoor_echo") == true);
        REQUIRE(encoded.at("scenes").at(1).at("indoor_echo") == false);

        data::script_document unpacked;

        REQUIRE(pkg::package_json_codec::script_from_json(
            pkg::json::parse(encoded.dump()), unpacked));

        REQUIRE(unpacked.scenes.at(0).indoor_echo);
        REQUIRE_FALSE(unpacked.scenes.at(1).indoor_echo);

        data::store reloaded(temp.path());
        const data::script_document &stored = reloaded.scripts().at(0);
        REQUIRE(stored.scenes.at(0).indoor_echo);
        REQUIRE_FALSE(stored.scenes.at(1).indoor_echo);
        REQUIRE(data::script_scene_echo(stored.scenes.at(0)));

        reloaded.maps().at(0).scenes.at(0).indoor_echo = false;
        REQUIRE(reloaded.map_save(reloaded.maps().at(0)));
        data::store unchanged(temp.path());
        REQUIRE(unchanged.scripts().at(0).scenes.at(0).indoor_echo);
    }

    SECTION("a legacy script backfills its echo snapshot on load") {
        const temp_dir temp;
        data::store first(temp.path());
        data::map &level = first.map_create();
        level.scene_add("hall", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
        level.scenes.at(0).indoor_echo = true;
        std::ignore = first.map_save(level);

        data::script_document &script = first.script_create("Story");
        script.map_id = level.id;
        REQUIRE(script.scene_add("hall", 0) == 0);
        script.scenes.at(0).indoor_echo = true;
        REQUIRE(script.line_add(0, "hello"));
        REQUIRE(first.script_save(script));

        const std::string path = script_document_path(temp.path(), script.id);

        nlohmann::json legacy =
            nlohmann::json::parse(file::file_io::read_text(path));

        legacy.at("scenes").at(0).erase("indoor_echo");
        write_file(path, legacy.dump(4));

        data::store backfilled(temp.path());
        REQUIRE(backfilled.scripts().at(0).scenes.at(0).indoor_echo);

        const nlohmann::json saved =
            nlohmann::json::parse(file::file_io::read_text(path));

        REQUIRE(saved.at("scenes").at(0).at("indoor_echo") == true);
    }

    SECTION("toggling a scene's echo updates its bound scripts") {
        const temp_dir temp;
        data::store user_store(temp.path());
        data::map &level = user_store.map_create();
        level.scene_add("hall", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
        level.scene_add("roof", {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
        std::ignore = user_store.map_save(level);

        data::script_document &script = user_store.script_create("Story");
        script.map_id = level.id;
        REQUIRE(script.scene_add("hall", 0) == 0);
        REQUIRE(script.scene_add("roof", 1) == 1);
        REQUIRE(script.line_add(0, "hello"));
        REQUIRE(user_store.script_save(script));

        REQUIRE(
            user_store.map_scene_echo_changed({.map = 0, .scene = 0}, true));

        data::store reloaded(temp.path());
        REQUIRE(reloaded.scripts().at(0).scenes.at(0).indoor_echo);
        REQUIRE_FALSE(reloaded.scripts().at(0).scenes.at(1).indoor_echo);

        REQUIRE(reloaded.map_scene_remove({.map = 0, .scene = 0}));
        REQUIRE_FALSE(reloaded.scripts().at(0).scenes.at(0).indoor_echo);

        REQUIRE_FALSE(
            reloaded.scripts().at(0).scenes.at(0).map_scene.has_value());
    }
}
