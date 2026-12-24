#include <string>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/pref_migration.h"
#include "manotete/tests/test_temp_dir.h"

namespace {
using manotete::engine::platform::file::file_io;
using manotete::engine::platform::file::join;
} // namespace

TEST_CASE("preference migration flattens the nested data layout",
          "[pref_migration]") {
    const manotete::tests::temp_dir temp;
    const std::string &base = temp.path();
    const std::string nested = join({.directory = base, .name = "Manotete"});

    SECTION("a base without a nested directory has nothing to migrate") {
        const manotete::engine::platform::pref_migration migration{base};
        REQUIRE_FALSE(migration.needed());
        REQUIRE_FALSE(migration.pending());
    }

    SECTION("every nested entry moves into the base directory") {
        REQUIRE(file_io::make_dir(join({nested, "characters"})));
        REQUIRE(file_io::write_text(join({nested, "settings.json"}), "old"));

        REQUIRE(
            file_io::write_text(join({nested, "characters/alice.txt"}), "a"));

        manotete::engine::platform::pref_migration migration{base};

        REQUIRE(migration.needed());

        while (migration.pending()) {
            migration.advance();
        }

        const auto status = migration.status();

        REQUIRE(status.step == status.total);
        REQUIRE(status.total == 2);
        REQUIRE(file_io::read_text(join({base, "settings.json"})) == "old");

        REQUIRE(file_io::read_text(join({base, "characters/alice.txt"})) ==
                "a");

        REQUIRE_FALSE(file_io::is_directory(nested));
    }

    SECTION("an occupied destination moves aside and the nested entry wins") {
        REQUIRE(file_io::make_dir(nested));
        REQUIRE(file_io::write_text(join({base, "settings.json"}), "fresh"));
        REQUIRE(file_io::write_text(join({nested, "settings.json"}), "old"));

        manotete::engine::platform::pref_migration migration{base};

        REQUIRE(migration.needed());

        while (migration.pending()) {
            migration.advance();
        }

        REQUIRE(file_io::read_text(join({base, "settings.json"})) == "old");

        const std::string backup =
            join({.directory = base, .name = "settings.json.migrated-backup"});

        REQUIRE(file_io::read_text(backup) == "fresh");
    }

    SECTION("a backup name that is taken too gains a random token") {
        REQUIRE(file_io::write_text(join({base, "settings.json"}), "fresh"));

        REQUIRE(file_io::write_text(
            join({base, "settings.json.migrated-backup"}), "b"));

        const std::string backup =
            manotete::engine::platform::migration_backup_name(
                join({.directory = base, .name = "settings.json"}));

        REQUIRE_FALSE(file_io::exists(backup));
        REQUIRE_FALSE(file_io::is_directory(backup));
    }
}
