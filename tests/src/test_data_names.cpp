#include "mano/game/data/package.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"
#include "mano/game/data/model.h"
#include "mano/game/data/naming.h"
#include "mano/game/data/rename.h"

#include "mano/tests/test_temp_dir.h"

namespace {

namespace i18n_keys = mano::engine::i18n::key;
namespace file = mano::engine::platform::file;

using mano::game::data::character;
using mano::game::data::export_character;
using mano::game::data::export_map;
using mano::game::data::import_character;
using mano::game::data::import_map;
using mano::game::data::map;
using mano::game::data::store;

std::string localized(std::string_view key) {
    return std::string(mano::engine::i18n::tr(key));
}

/** The localized text of `key` with `name` filled into its `%s`. */
std::string message_named(std::string_view key, const std::string &name) {
    std::string text = localized(key);
    const std::size_t placeholder = text.find("%s");

    if (placeholder == std::string::npos) {
        return text;
    }

    text.replace(placeholder, 2, name);
    return text;
}

void write_asset(const std::string &path, const std::string &text) {
    const std::size_t slash = path.find_last_of("/\\");

    const std::string parent =
        slash == std::string::npos ? std::string() : path.substr(0, slash);

    if (!parent.empty() && !file::exists(parent)) {
        REQUIRE(file::make_dir(parent));
    }

    REQUIRE(file::write_text(path, text));
}

std::size_t entry_count(const std::string &directory) {
    std::error_code error;
    std::size_t count = 0;

    for (const std::filesystem::directory_entry &item :
         std::filesystem::directory_iterator(file::native_path(directory),
                                             error)) {
        static_cast<void>(item);
        ++count;
    }

    REQUIRE_FALSE(error);
    return count;
}

bool staging_leftover(const std::string &directory) {
    std::error_code error;

    for (const std::filesystem::directory_entry &item :
         std::filesystem::directory_iterator(file::native_path(directory),
                                             error)) {
        const std::string name = item.path().filename().string();

        if (name.rfind(".manoimport_", 0) == 0 ||
            name.rfind(".manobackup_", 0) == 0 ||
            name.rfind(".manomove_", 0) == 0) {
            return true;
        }
    }

    REQUIRE_FALSE(error);
    return false;
}

} // namespace

TEST_CASE("default character names stay unique", "[data][names]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const std::string base = localized(i18n_keys::characterNew);

    {
        store data(user_dir);

        REQUIRE(data.character_create().name == base);
        REQUIRE(data.character_create().name == base + " 2");
        REQUIRE(data.character_create().name == base + " 3");

        REQUIRE(data.characters().size() == 3);
        REQUIRE(data.characters()[0].id == base);
        REQUIRE(data.characters()[2].id == base + " 3");

        REQUIRE(
            file::exists(data.path("characters/" + base) + "/character.json"));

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

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("default map names stay unique", "[data][names]") {
    const std::string user_dir = mano::tests::make_temp_dir();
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

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("renaming frees the old default name and moves the folder",
          "[data][names]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const std::string base = localized(i18n_keys::characterNew);

    store data(user_dir);
    data.character_create();
    data.character_create();
    data.character_create();

    REQUIRE(mano::game::data::character_rename(data, 1, "Hina").empty());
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

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("renaming a character rewrites its preset voice paths",
          "[data][names]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    store data(user_dir);
    character &actor = data.character_create();
    REQUIRE(mano::game::data::character_rename(data, 0, "Yuki").empty());

    mano::game::data::preset *greeting = actor.preset_add();
    REQUIRE(greeting != nullptr);
    greeting->name = "hello";
    greeting->text = "Hi.";
    greeting->voice = "characters/Yuki/presets/hello.mp3";

    REQUIRE(data.character_save(actor));

    write_asset(data.path("characters/Yuki/presets/hello.mp3"), "preset voice");

    REQUIRE(mano::game::data::character_rename(data, 0, "Hina").empty());

    REQUIRE(data.characters()[0].presets[0].voice ==
            "characters/Hina/presets/hello.mp3");

    REQUIRE(file::exists(data.path("characters/Hina/presets/hello.mp3")));

    REQUIRE_FALSE(file::exists(data.path("characters/Yuki/presets/hello.mp3")));

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("rename validates its name and rejects duplicates", "[data][names]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    store data(user_dir);
    data.character_create();
    data.character_create();
    data.map_create();
    data.map_create();

    REQUIRE(mano::game::data::character_rename(data, 9, "y") ==
            i18n_keys::errRenameFailed);

    REQUIRE(mano::game::data::character_rename(data, 0, "   ") ==
            i18n_keys::errNameEmpty);

    REQUIRE(mano::game::data::character_rename(data, 0, "a/b") ==
            i18n_keys::errNameInvalid);

    REQUIRE(mano::game::data::character_rename(data, 0, "CON") ==
            i18n_keys::errNameInvalid);

    REQUIRE(mano::game::data::character_rename(data, 0, " Yuki ").empty());
    REQUIRE(data.characters()[0].id == "Yuki");
    REQUIRE(data.characters()[0].name == "Yuki");

    REQUIRE(mano::game::data::character_rename(data, 0, "Yuki").empty());
    REQUIRE(data.characters()[0].name == "Yuki");

    REQUIRE(mano::game::data::character_rename(data, 1, " yuki ") ==
            i18n_keys::errNameDuplicateCharacter);

    REQUIRE(mano::game::data::map_rename(data, 0, "Sala").empty());
    REQUIRE(data.maps()[0].id == "Sala");

    REQUIRE(mano::game::data::map_rename(data, 1, "SALA") ==
            i18n_keys::errNameDuplicateMap);

    REQUIRE(mano::game::data::map_rename(data, 1, ".") ==
            i18n_keys::errNameInvalid);

    REQUIRE(file::exists(data.path("characters/Yuki") + "/character.json"));
    REQUIRE(file::exists(data.path("maps/Sala") + "/map.json"));

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("names compare trimmed and case folded", "[data][names]") {
    using mano::game::data::name_folded;
    using mano::game::data::name_trim;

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
    using mano::game::data::name_capacity;
    using mano::game::data::name_usable;

    REQUIRE(name_usable("Yuki"));
    REQUIRE(name_usable("中文 地图"));
    REQUIRE(name_usable("a.b"));

    REQUIRE_FALSE(name_usable(""));
    REQUIRE_FALSE(name_usable("."));
    REQUIRE_FALSE(name_usable(".."));
    REQUIRE_FALSE(name_usable("a/b"));
    REQUIRE_FALSE(name_usable("a\\b"));
    REQUIRE_FALSE(name_usable("a:b"));
    REQUIRE_FALSE(name_usable("a*b"));
    REQUIRE_FALSE(name_usable("a?b"));
    REQUIRE_FALSE(name_usable("a\"b"));
    REQUIRE_FALSE(name_usable("a<b"));
    REQUIRE_FALSE(name_usable("a>b"));
    REQUIRE_FALSE(name_usable("a|b"));
    REQUIRE_FALSE(name_usable("a\tb"));
    REQUIRE_FALSE(name_usable("tail."));
    REQUIRE_FALSE(name_usable("tail "));
    REQUIRE_FALSE(name_usable("CON"));
    REQUIRE_FALSE(name_usable("con.txt"));
    REQUIRE_FALSE(name_usable(std::string(name_capacity, 'a')));
}

TEST_CASE("name repairs always produce usable folder names", "[data][names]") {
    using mano::game::data::name_repair;
    using mano::game::data::name_usable;

    REQUIRE(name_repair("  Yuki  ", "fallback") == "Yuki");
    REQUIRE(name_repair("a/b\\c", "fallback") == "a_b_c");
    REQUIRE(name_repair("tail. . .", "fallback") == "tail");
    REQUIRE(name_repair("", "fallback") == "fallback");
    REQUIRE(name_repair("...", "fallback") == "fallback");

    /** The repair keeps the console device base intact before the extension,
        because Windows reserves it whatever follows the first dot. */
    REQUIRE(name_repair("CON", "fallback") == "CON_");

    REQUIRE(name_repair("con.txt", "fallback") == "con_.txt");
    REQUIRE(name_repair("Lpt9.abc", "fallback") == "Lpt9_.abc");

    REQUIRE(name_usable(name_repair("con.txt", "fallback")));
    REQUIRE(name_usable(name_repair("NUL", "fallback")));
}

TEST_CASE("name lookups ignore the entity itself", "[data][names]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    store data(user_dir);

    data.character_create();
    REQUIRE(mano::game::data::character_rename(data, 0, "Yuki").empty());
    const std::string actor_id = data.characters()[0].id;
    REQUIRE(actor_id == "Yuki");

    data.map_create();
    REQUIRE(mano::game::data::map_rename(data, 0, "Sala").empty());
    const std::string level_id = data.maps()[0].id;
    REQUIRE(level_id == "Sala");

    REQUIRE(data.character_name_taken("Yuki"));
    REQUIRE(data.character_name_taken(" yuki "));
    REQUIRE(data.character_name_taken("\tYUKI\n"));
    REQUIRE_FALSE(data.character_name_taken("Yui"));
    REQUIRE_FALSE(data.character_name_taken(""));
    REQUIRE_FALSE(data.character_name_taken("   "));

    REQUIRE_FALSE(data.character_name_taken("yuki", actor_id));
    REQUIRE_FALSE(data.character_name_taken(" YUKI ", actor_id));
    REQUIRE(data.character_name_taken("yuki", "someone else"));

    REQUIRE(data.map_name_taken("SALA"));
    REQUIRE(data.map_name_taken(" sala "));
    REQUIRE_FALSE(data.map_name_taken("Hall"));
    REQUIRE_FALSE(data.map_name_taken(""));

    REQUIRE_FALSE(data.map_name_taken("sala", level_id));
    REQUIRE(data.map_name_taken("Sala", "somewhere else"));

    REQUIRE_FALSE(data.character_name_taken("Sala"));
    REQUIRE_FALSE(data.map_name_taken("Yuki"));

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("importing a package whose name folds onto another is rejected",
          "[data][names][package]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();

    const std::string doubled_character = source_dir + "/doubled.manocharacter";
    const std::string folded_character = source_dir + "/folded.manocharacter";
    const std::string empty_character = source_dir + "/empty.manocharacter";

    const std::string reserved_character =
        source_dir + "/reserved.manocharacter";

    const std::string doubled_map = source_dir + "/doubled.manomap";
    const std::string folded_map = source_dir + "/folded.manomap";

    {
        store source(source_dir);

        character &actor = source.character_create();
        REQUIRE(mano::game::data::character_rename(source, 0, "Alice").empty());
        REQUIRE(export_character(source, actor, doubled_character).ok);

        actor.name = "alice";
        REQUIRE(export_character(source, actor, folded_character).ok);

        actor.name = "   ";
        REQUIRE(export_character(source, actor, empty_character).ok);

        actor.name = "CON";
        REQUIRE(export_character(source, actor, reserved_character).ok);

        map &level = source.map_create();
        REQUIRE(mano::game::data::map_rename(source, 0, "Sala").empty());
        REQUIRE(export_map(source, level, doubled_map).ok);

        level.name = "sala";
        REQUIRE(export_map(source, level, folded_map).ok);
    }

    store target(target_dir);

    target.character_create();
    REQUIRE(mano::game::data::character_rename(target, 0, "Alice").empty());

    target.map_create();
    REQUIRE(mano::game::data::map_rename(target, 0, "Sala").empty());

    const std::size_t entries_before = entry_count(target_dir);
    std::string imported_id;

    const auto doubled =
        import_character(target, doubled_character, false, imported_id);

    REQUIRE_FALSE(doubled.ok);
    REQUIRE(doubled.error == localized(i18n_keys::packageErrorConflict));
    REQUIRE(imported_id.empty());

    const auto folded =
        import_character(target, folded_character, false, imported_id);

    REQUIRE_FALSE(folded.ok);

    REQUIRE(folded.error ==
            message_named(i18n_keys::errNameDuplicateCharacter, "alice"));

    const auto empty =
        import_character(target, empty_character, false, imported_id);

    REQUIRE_FALSE(empty.ok);
    REQUIRE(empty.error == localized(i18n_keys::packageErrorFormat));

    const auto reserved =
        import_character(target, reserved_character, false, imported_id);

    REQUIRE_FALSE(reserved.ok);

    REQUIRE(reserved.error ==
            message_named(i18n_keys::packageErrorName, "CON"));

    const auto map_doubled =
        import_map(target, doubled_map, false, imported_id);

    REQUIRE_FALSE(map_doubled.ok);
    REQUIRE(map_doubled.error == localized(i18n_keys::packageErrorConflict));

    const auto map_folded = import_map(target, folded_map, false, imported_id);

    REQUIRE_FALSE(map_folded.ok);

    REQUIRE(map_folded.error ==
            message_named(i18n_keys::errNameDuplicateMap, "sala"));

    REQUIRE(target.characters().size() == 1);
    REQUIRE(target.maps().size() == 1);
    REQUIRE(entry_count(target_dir) == entries_before);
    REQUIRE_FALSE(staging_leftover(target_dir));

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}

TEST_CASE("importing the same name updates instead of clashing",
          "[data][names][package]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();

    const std::string self_path = source_dir + "/self.manocharacter";

    {
        store source(source_dir);

        character &actor = source.character_create();
        REQUIRE(mano::game::data::character_rename(source, 0, "Alice").empty());
        actor.expression_add("smile", "characters/Alice/smile.webp");
        source.character_save(actor);
        write_asset(source.path("characters/Alice/smile.webp"), "sprite");

        REQUIRE(export_character(source, actor, self_path).ok);
    }

    store target(target_dir);

    target.character_create();
    REQUIRE(mano::game::data::character_rename(target, 0, "Alice").empty());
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

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}
