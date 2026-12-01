#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "mano/engine/platform/file.h"

#include "mano/game/data/model.h"
#include "mano/game/data/package.h"

#include "mano/tests/test_temp_dir.h"

namespace {

using mano::game::data::export_map;
using mano::game::data::import_map;
using mano::game::data::map;
using mano::game::data::store;

void write_file(const std::string &path, const std::string &text) {
    std::ofstream stream(path, std::ios::binary);
    stream << text;
}

} // namespace

TEST_CASE("map scenes roundtrip indoor_echo", "[data_io][scene_echo]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    {
        store user_store(user_dir);
        map &created = user_store.map_create();
        created.scene_add("quiet", 0.0f, 0.0f, 0.0f, 0.0f);
        created.scene_add("hall", 0.0f, 0.0f, 0.0f, 0.0f);
        created.scenes[0].indoor_echo = true;
        created.scenes[1].indoor_echo = false;
        user_store.map_save(created);
    }

    {
        store user_store(user_dir);
        REQUIRE(user_store.maps().size() == 1);
        const map &loaded = user_store.maps()[0];
        REQUIRE(loaded.scenes.size() == 2);
        REQUIRE(loaded.scenes[0].name == "quiet");
        REQUIRE(loaded.scenes[0].indoor_echo);
        REQUIRE(loaded.scenes[1].name == "hall");
        REQUIRE_FALSE(loaded.scenes[1].indoor_echo);
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("a map json without indoor_echo defaults it to false",
          "[data_io][scene_echo]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    const std::string map_dir =
        mano::engine::platform::file::join(user_dir, "maps/m_1");

    mano::engine::platform::file::make_dir(map_dir);

    write_file(mano::engine::platform::file::join(map_dir, "map.json"),
               R"({
                     "id": "m_1",
                     "name": "旧地图",
                     "scenes": [
                         {"name": "教室"},
                         {"name": "大厅", "indoor_echo": true}
                     ]
                 })");

    store user_store(user_dir);
    REQUIRE(user_store.maps().size() == 1);
    const map &loaded = user_store.maps()[0];
    REQUIRE(loaded.scenes.size() == 2);
    REQUIRE_FALSE(loaded.scenes[0].indoor_echo);
    REQUIRE(loaded.scenes[1].indoor_echo);

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("a map package carries indoor_echo", "[package][scene_echo]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();
    const std::string package_path = source_dir + "/echo.manomap";

    {
        store source(source_dir);
        map &level = source.map_create();
        level.scene_add("quiet", 0.0f, 0.0f, 0.0f, 0.0f);
        level.scene_add("hall", 0.0f, 0.0f, 0.0f, 0.0f);
        level.scenes[0].indoor_echo = true;
        source.map_save(level);

        const auto exported = export_map(source, level, package_path);
        REQUIRE(exported.ok);
    }

    {
        store target(target_dir);
        std::string imported_id;

        const auto imported =
            import_map(target, package_path, false, imported_id);

        REQUIRE(imported.ok);
        REQUIRE_FALSE(imported_id.empty());

        const std::size_t index = target.map_reload(imported_id);
        REQUIRE(index != SIZE_MAX);
        REQUIRE(target.maps()[index].scenes.size() == 2);
        REQUIRE(target.maps()[index].scenes[0].indoor_echo);
        REQUIRE_FALSE(target.maps()[index].scenes[1].indoor_echo);
    }

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}
