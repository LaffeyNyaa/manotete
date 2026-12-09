#include <cstddef>
#include <string>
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

using manotete::game::data::character;
using manotete::game::data::character_rename;
using manotete::game::data::export_character;
using manotete::game::data::export_map;
using manotete::game::data::import_character;
using manotete::game::data::import_map;
using manotete::game::data::map;
using manotete::game::data::map_rename;
using manotete::game::data::package_result;
using manotete::game::data::store;
using manotete::tests::localized;
using manotete::tests::message_named;
using manotete::tests::temp_dir;
using manotete::tests::write_file;

std::size_t entry_count(const std::string &directory) {
    return file::entries(directory).size();
}

bool staging_leftover(const std::string &directory) {
    for (const std::string &name : file::entries(directory)) {
        if (name.rfind(".manoteteimport_", 0) == 0 ||
            name.rfind(".manotetebackup_", 0) == 0 ||
            name.rfind(".manotetemove_", 0) == 0) {
            return true;
        }
    }

    return false;
}

void expect_import_failure(store &target, bool character_kind,
                           const std::string &path, const std::string &error) {
    std::string imported_id;

    const package_result result =
        character_kind ? import_character(target, path, false, imported_id)
                       : import_map(target, path, false, imported_id);

    REQUIRE_FALSE(result.ok);
    REQUIRE(result.error == error);
    REQUIRE(imported_id.empty());
}

} // namespace

TEST_CASE("default entity names stay unique", "[data][names]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();

    SECTION("characters") {
        const std::string base = localized(i18n_keys::characterNew);

        {
            store data(user_dir);
            REQUIRE(data.character_create().name == base);
            REQUIRE(data.character_create().name == base + " 2");
            REQUIRE(data.character_create().name == base + " 3");
            REQUIRE(data.characters().size() == 3);
            REQUIRE(data.characters()[0].id == base);
            REQUIRE(data.characters()[2].id == base + " 3");

            REQUIRE(file::exists(data.path("characters/" + base) +
                                 "/character.json"));

            REQUIRE(file::exists(data.path("characters/" + base + " 3") +
                                 "/character.json"));
        }

        {
            store reopened(user_dir);
            REQUIRE(reopened.characters().size() == 3);
            REQUIRE(reopened.characters()[0].name == base);
            REQUIRE(reopened.characters()[1].name == base + " 2");
            REQUIRE(reopened.characters()[2].id == base + " 3");
            REQUIRE(reopened.characters()[2].name == base + " 3");
        }
    }

    SECTION("maps") {
        const std::string base = localized(i18n_keys::mapNew);

        {
            store data(user_dir);
            REQUIRE(data.map_create().name == base);
            REQUIRE(data.map_create().name == base + " 2");
            REQUIRE(data.map_create().name == base + " 3");
            REQUIRE(data.maps().size() == 3);
            REQUIRE(data.maps()[2].id == base + " 3");
        }

        {
            store reopened(user_dir);
            REQUIRE(reopened.maps().size() == 3);
            REQUIRE(reopened.maps()[1].name == base + " 2");
            REQUIRE(reopened.maps()[1].id == base + " 2");
        }
    }
}

TEST_CASE("renaming frees the old default name and moves the folder",
          "[data][names]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();
    const std::string base = localized(i18n_keys::characterNew);
    store data(user_dir);
    data.character_create();
    data.character_create();
    data.character_create();
    REQUIRE(character_rename(data, 1, "Hina").empty());
    REQUIRE(data.characters()[1].id == "Hina");
    REQUIRE(data.characters()[1].name == "Hina");
    REQUIRE(file::exists(data.path("characters/Hina") + "/character.json"));
    REQUIRE_FALSE(file::exists(data.path("characters/" + base + " 2")));
    REQUIRE(data.character_create().name == base + " 2");
    REQUIRE(data.character_create().name == base + " 4");
    REQUIRE(data.characters().size() == 5);

    for (const character &item : data.characters()) {
        REQUIRE(item.id == item.name);
        REQUIRE_FALSE(data.character_name_taken(item.name, item.id));
    }
}

TEST_CASE("renaming a character rewrites its preset voice paths",
          "[data][names]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();
    store data(user_dir);
    character &actor = data.character_create();
    REQUIRE(character_rename(data, 0, "Yuki").empty());
    manotete::game::data::preset *greeting = actor.preset_add();
    REQUIRE(greeting != nullptr);
    greeting->name = "hello";
    greeting->text = "Hi.";
    greeting->voice = "characters/Yuki/presets/hello.mp3";
    REQUIRE(data.character_save(actor));
    write_file(data.path("characters/Yuki/presets/hello.mp3"), "preset voice");
    REQUIRE(character_rename(data, 0, "Hina").empty());

    REQUIRE(data.characters()[0].presets[0].voice ==
            "characters/Hina/presets/hello.mp3");

    REQUIRE(file::exists(data.path("characters/Hina/presets/hello.mp3")));
    REQUIRE_FALSE(file::exists(data.path("characters/Yuki/presets/hello.mp3")));
}

TEST_CASE("rename validates its name and rejects duplicates", "[data][names]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();
    store data(user_dir);
    data.character_create();
    data.character_create();
    data.map_create();
    data.map_create();
    REQUIRE(character_rename(data, 9, "y") == i18n_keys::errRenameFailed);
    REQUIRE(character_rename(data, 0, "   ") == i18n_keys::errNameEmpty);
    REQUIRE(character_rename(data, 0, "a/b") == i18n_keys::errNameInvalid);
    REQUIRE(character_rename(data, 0, "CON") == i18n_keys::errNameInvalid);
    REQUIRE(character_rename(data, 0, " Yuki ").empty());
    REQUIRE(data.characters()[0].id == "Yuki");
    REQUIRE(data.characters()[0].name == "Yuki");
    REQUIRE(character_rename(data, 0, "Yuki").empty());

    REQUIRE(character_rename(data, 1, " yuki ") ==
            i18n_keys::errNameDuplicateCharacter);

    REQUIRE(map_rename(data, 0, "Sala").empty());
    REQUIRE(data.maps()[0].id == "Sala");
    REQUIRE(map_rename(data, 1, "SALA") == i18n_keys::errNameDuplicateMap);
    REQUIRE(map_rename(data, 1, ".") == i18n_keys::errNameInvalid);
    REQUIRE(file::exists(data.path("characters/Yuki") + "/character.json"));
    REQUIRE(file::exists(data.path("maps/Sala") + "/map.json"));
}

TEST_CASE("names compare trimmed and case folded", "[data][names]") {
    using manotete::game::data::name_folded;
    using manotete::game::data::name_trim;
    REQUIRE(name_trim("  Yuki\t") == "Yuki");
    REQUIRE(name_trim("\r\nYuki ") == "Yuki");
    REQUIRE(name_trim("Yu ki") == "Yu ki");
    REQUIRE(name_trim("   ") == "");
    REQUIRE(name_folded("  YUKI ") == "yuki");
    REQUIRE(name_folded("小雪Yuki") == "小雪yuki");
    REQUIRE(name_folded("") == "");
    REQUIRE(name_folded("   ") == "");
}

TEST_CASE("names usable as folders are limited", "[data][names]") {
    using manotete::game::data::name_capacity;
    using manotete::game::data::name_usable;

    for (const char *name : {"Yuki", "中文 地图", "a.b"}) {
        REQUIRE(name_usable(name));
    }

    for (const char *name :

         {"", ".", "..", "a/b", "a\\b", "a:b", "a*b", "a?b", "a\"b", "a<b",
          "a>b", "a|b", "a\tb", "tail.", "tail ", "CON", "con.txt"}) {
        REQUIRE_FALSE(name_usable(name));
    }

    REQUIRE_FALSE(name_usable(std::string(name_capacity, 'a')));
}

TEST_CASE("name repairs always produce usable folder names", "[data][names]") {
    using manotete::game::data::name_repair;
    using manotete::game::data::name_usable;

    for (const auto &[input, expected] : {std::pair{"  Yuki  ", "Yuki"},
                                          {"a/b\\c", "a_b_c"},
                                          {"tail. . .", "tail"},
                                          {"", "fallback"},
                                          {"...", "fallback"},
                                          {"CON", "CON_"},
                                          {"con.txt", "con_.txt"},
                                          {"Lpt9.abc", "Lpt9_.abc"}}) {
        REQUIRE(name_repair(input, "fallback") == expected);
    }

    REQUIRE(name_usable(name_repair("con.txt", "fallback")));
    REQUIRE(name_usable(name_repair("NUL", "fallback")));
}

TEST_CASE("name lookups ignore the entity itself", "[data][names]") {
    const temp_dir user_temp;
    const std::string &user_dir = user_temp.path();
    store data(user_dir);
    data.character_create();
    REQUIRE(character_rename(data, 0, "Yuki").empty());
    const std::string actor_id = data.characters()[0].id;
    REQUIRE(actor_id == "Yuki");
    data.map_create();
    REQUIRE(map_rename(data, 0, "Sala").empty());
    const std::string level_id = data.maps()[0].id;
    REQUIRE(level_id == "Sala");
    for (const char *name : {"Yuki", " yuki ", "\tYUKI\n"}) {
        REQUIRE(data.character_name_taken(name));
    }

    for (const char *name : {"Yui", "", "   "}) {
        REQUIRE_FALSE(data.character_name_taken(name));
    }

    REQUIRE_FALSE(data.character_name_taken("yuki", actor_id));
    REQUIRE_FALSE(data.character_name_taken(" YUKI ", actor_id));
    REQUIRE(data.character_name_taken("yuki", "someone else"));

    for (const char *name : {"SALA", " sala "}) {
        REQUIRE(data.map_name_taken(name));
    }

    for (const char *name : {"Hall", ""}) {
        REQUIRE_FALSE(data.map_name_taken(name));
    }

    REQUIRE_FALSE(data.map_name_taken("sala", level_id));
    REQUIRE(data.map_name_taken("Sala", "somewhere else"));
    REQUIRE_FALSE(data.character_name_taken("Sala"));
    REQUIRE_FALSE(data.map_name_taken("Yuki"));
}

TEST_CASE("package imports resolve display names", "[data][names][package]") {
    const temp_dir source_temp;
    const std::string &source_dir = source_temp.path();
    const temp_dir target_temp;
    const std::string &target_dir = target_temp.path();

    const std::string doubled_character =
        source_dir + "/doubled.manotetecharacter";

    const std::string folded_character =
        source_dir + "/folded.manotetecharacter";

    const std::string empty_character = source_dir + "/empty.manotetecharacter";

    const std::string reserved_character =
        source_dir + "/reserved.manotetecharacter";

    const std::string doubled_map = source_dir + "/doubled.manotetemap";
    const std::string folded_map = source_dir + "/folded.manotetemap";
    const std::string self_path = source_dir + "/self.manotetecharacter";

    {
        store source(source_dir);
        character &actor = source.character_create();
        REQUIRE(character_rename(source, 0, "Alice").empty());

        for (const auto &[name, path] : {std::pair{"Alice", doubled_character},
                                         {"alice", folded_character},
                                         {"   ", empty_character},
                                         {"CON", reserved_character}}) {
            actor.name = name;
            REQUIRE(export_character(source, actor, path).ok);
        }

        map &level = source.map_create();
        REQUIRE(map_rename(source, 0, "Sala").empty());
        REQUIRE(export_map(source, level, doubled_map).ok);
        level.name = "sala";
        REQUIRE(export_map(source, level, folded_map).ok);

        actor.name = "Alice";
        actor.expression_add("smile", "characters/Alice/smile.webp");
        source.character_save(actor);
        write_file(source.path("characters/Alice/smile.webp"), "sprite");
        REQUIRE(export_character(source, actor, self_path).ok);
    }

    store target(target_dir);
    target.character_create();
    REQUIRE(character_rename(target, 0, "Alice").empty());
    target.map_create();
    REQUIRE(map_rename(target, 0, "Sala").empty());
    const std::size_t entries_before = entry_count(target_dir);

    expect_import_failure(target, true, doubled_character,
                          localized(i18n_keys::packageErrorConflict));

    expect_import_failure(
        target, true, folded_character,
        message_named(i18n_keys::errNameDuplicateCharacter, "alice"));

    expect_import_failure(target, true, empty_character,
                          localized(i18n_keys::packageErrorFormat));

    expect_import_failure(target, true, reserved_character,
                          message_named(i18n_keys::packageErrorName, "CON"));

    expect_import_failure(target, false, doubled_map,
                          localized(i18n_keys::packageErrorConflict));

    expect_import_failure(
        target, false, folded_map,
        message_named(i18n_keys::errNameDuplicateMap, "sala"));

    REQUIRE(target.characters().size() == 1);
    REQUIRE(target.maps().size() == 1);
    REQUIRE(entry_count(target_dir) == entries_before);
    REQUIRE_FALSE(staging_leftover(target_dir));

    const std::string actor_id = target.characters()[0].id;
    std::string imported_id;

    const auto conflict =
        import_character(target, self_path, false, imported_id);

    REQUIRE_FALSE(conflict.ok);
    REQUIRE(conflict.error == localized(i18n_keys::packageErrorConflict));
    REQUIRE(imported_id.empty());

    const auto replaced =
        import_character(target, self_path, true, imported_id);

    REQUIRE(replaced.ok);
    REQUIRE(imported_id == actor_id);
    const std::size_t index = target.character_reload(actor_id);
    REQUIRE(index != SIZE_MAX);
    REQUIRE(target.characters()[index].name == "Alice");
    REQUIRE(target.characters()[index].id == "Alice");
    REQUIRE(target.characters()[index].expressions.size() == 1);
    REQUIRE(file::exists(target.path("characters/Alice/smile.webp")));
}
