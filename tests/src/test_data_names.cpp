#include <string>
#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/naming.h"
#include "manotete/game/data/package.h"
#include "manotete/game/data/rename.h"
#include "manotete/tests/test_files.h"
#include "manotete/tests/test_i18n.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
namespace i18n_keys = manotete::engine::i18n::key;
namespace file = manotete::engine::platform::file;

using namespace manotete::game::data;
using manotete::tests::localized;
using manotete::tests::message_named;
using manotete::tests::temp_dir;
using manotete::tests::write_file;
} // namespace

TEST_CASE("names fold and packages resolve names", "[data][names][package]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();

    SECTION("trimming and folding ignore ASCII case and space") {
        REQUIRE(name_trim("  Yuki\t") == "Yuki");
        REQUIRE(name_folded("  YUKI ") == "yuki");
        REQUIRE_FALSE(name_usable(std::string(name_capacity, 'a')));

        for (const std::string_view name :
             {"", ".", "a/b", "a:b", "tail.", "CON"}) {
            REQUIRE_FALSE(name_usable(name));
        }

        REQUIRE(name_usable("中文 地图"));

        for (const auto &[input, expected] : {
                 std::pair{"  Yuki  ", "Yuki"},
                 {"a/b\\c", "a_b_c"},
                 {"tail. . .", "tail"},
                 {"CON", "CON_"},
             }) {
            REQUIRE(name_repair(input, "fallback") == expected);
        }
    }

    SECTION("default names stay unique and a rename frees one") {
        const std::string base = localized(i18n_keys::characterNew);
        store data(user_dir);
        REQUIRE(data.character_create().name == base);
        REQUIRE(data.character_create().name == base + " 2");
        REQUIRE(store::character_rename(data, 1, "Hina").empty());

        REQUIRE_FALSE(
            file::file_io::exists(data.path("characters/" + base + " 2")));
    }

    SECTION("a rename validates, cascades and rejects a duplicate") {
        store data(user_dir);
        data.character_create();
        data.character_create();
        data.map_create();
        data.map_create();

        REQUIRE(store::character_rename(data, 0, "a/b") ==
                i18n_keys::errNameInvalid);

        REQUIRE(store::character_rename(data, 0, " Yuki ").empty());

        REQUIRE(store::character_rename(data, 1, " yuki ") ==
                i18n_keys::errNameDuplicateCharacter);

        auto *greeting = data.characters().at(0).preset_add();
        greeting->name = "hello";
        greeting->voice = "characters/Yuki/presets/hello.ogg";
        REQUIRE(data.character_save(data.characters().at(0)));
        write_file(data.path("characters/Yuki/presets/hello.ogg"), "voice");
        REQUIRE(store::character_rename(data, 0, "Hina").empty());

        REQUIRE(data.characters().at(0).presets.at(0).voice ==
                "characters/Hina/presets/hello.ogg");

        REQUIRE_FALSE(file::file_io::exists(
            data.path("characters/Yuki/presets/hello.ogg")));

        REQUIRE(store::map_rename(data, 0, "Sala").empty());

        REQUIRE(store::map_rename(data, 1, "SALA") ==
                i18n_keys::errNameDuplicateMap);

        REQUIRE_FALSE(
            data.character_name_taken("hina", data.characters().at(0).id));

        REQUIRE(data.character_name_taken("hina", "someone else"));
        REQUIRE_FALSE(data.map_name_taken("sala", data.maps().at(0).id));
    }

    SECTION("package imports resolve display names") {
        const temp_dir source_temp;
        const temp_dir target_temp;
        const std::string folded = source_temp.path() + "/folded.character";
        const std::string reserved = source_temp.path() + "/reserved.character";
        store source(source_temp.path());
        character &actor = source.character_create();
        actor.name = "alice";
        REQUIRE(package_ops::export_character(source, actor, folded).ok);
        actor.name = "CON";
        REQUIRE(package_ops::export_character(source, actor, reserved).ok);

        store target(target_temp.path());
        target.character_create();
        REQUIRE(store::character_rename(target, 0, "Alice").empty());
        std::string imported;

        REQUIRE(package_ops::import_character(target, folded, false, imported)
                    .error ==
                message_named(i18n_keys::errNameDuplicateCharacter, "alice"));

        REQUIRE(package_ops::import_character(target, reserved, false, imported)
                    .error ==
                message_named(i18n_keys::packageErrorName, "CON"));
    }
}

TEST_CASE("only a bare id is joined into a library path", "[data][names]") {
    for (const std::string_view id :
         {"", ".", "..", "a/b", "a\\b", "../a", "/abs", "a/../b"}) {
        REQUIRE_FALSE(id_usable(id));
    }

    for (const std::string_view id : {"aki", "中文 id", "map-7", "a.b"}) {
        REQUIRE(id_usable(id));
    }
}
