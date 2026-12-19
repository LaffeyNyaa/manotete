#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/package.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
using manotete::engine::platform::file::join;
using manotete::engine::platform::file::make_dir;
using manotete::game::data::export_map;
using manotete::game::data::import_map;
using manotete::game::data::map;
using manotete::game::data::store;
using manotete::tests::temp_dir;
using manotete::tests::write_file;
} // namespace

TEST_CASE("indoor_echo survives storage, defaults and packaging",
          "[scene_echo]") {
    SECTION("a saved map roundtrips indoor_echo") {
        const temp_dir temp;

        {
            store user_store(temp.path());
            map &created = user_store.map_create();

            created.scene_add("quiet",
                              {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});

            created.scene_add("hall",
                              {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});

            created.scenes.at(0).indoor_echo = true;
            std::ignore = user_store.map_save(created);
        }

        store user_store(temp.path());
        REQUIRE(user_store.maps().at(0).scenes.at(0).indoor_echo);
        REQUIRE_FALSE(user_store.maps().at(0).scenes.at(1).indoor_echo);
    }

    SECTION("a map json without indoor_echo defaults it to false") {
        const temp_dir temp;

        const std::string map_dir =
            join({.directory = temp.path(), .name = "maps/m_1"});

        make_dir(map_dir);

        write_file(join({.directory = map_dir, .name = "map.json"}),
                   R"({"id":"m_1","name":"旧地图","scenes":[{"name":"教室"},)"
                   R"({"name":"大厅","indoor_echo":true}]})");

        store user_store(temp.path());
        REQUIRE_FALSE(user_store.maps().at(0).scenes.at(0).indoor_echo);
        REQUIRE(user_store.maps().at(0).scenes.at(1).indoor_echo);
    }

    SECTION("a map package carries indoor_echo") {
        const temp_dir source_temp;
        const temp_dir target_temp;

        const std::string package_path =
            source_temp.path() + "/echo.manotetemap";

        {
            store source(source_temp.path());
            map &level = source.map_create();

            level.scene_add("quiet",
                            {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});

            level.scene_add("hall",
                            {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});

            level.scenes.at(0).indoor_echo = true;
            std::ignore = source.map_save(level);
            REQUIRE(export_map(source, level, package_path).ok);
        }

        store target(target_temp.path());
        std::string imported_id;
        REQUIRE(import_map(target, package_path, false, imported_id).ok);

        const std::size_t index =
            target.map_reload(imported_id).value_or(SIZE_MAX);

        REQUIRE(target.maps().at(index).scenes.at(0).indoor_echo);
        REQUIRE_FALSE(target.maps().at(index).scenes.at(1).indoor_echo);
    }
}
