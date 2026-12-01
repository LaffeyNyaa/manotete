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

/** The duplicate-name message with `name` in place of `%s`. */
std::string duplicate_message(std::string_view key, const std::string &name) {
    std::string text = localized(key);
    const std::size_t placeholder = text.find("%s");

    if (placeholder == std::string::npos) {
        return text;
    }

    text.replace(placeholder, 2, name);

    return text;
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
            name.rfind(".manobackup_", 0) == 0) {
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

        const std::string first = data.character_create().name;
        REQUIRE(first == base);

        const std::string second = data.character_create().name;
        REQUIRE(second == base + " 2");

        const std::string third = data.character_create().name;
        REQUIRE(third == base + " 3");

        REQUIRE(data.characters().size() == 3);
        REQUIRE(data.characters()[0].id == "char_001");
        REQUIRE(data.characters()[1].id == "char_002");
        REQUIRE(data.characters()[2].id == "char_003");
    }

    {
        store reopened(user_dir);
        REQUIRE(reopened.characters().size() == 3);
        REQUIRE(reopened.characters()[0].name == base);
        REQUIRE(reopened.characters()[1].name == base + " 2");
        REQUIRE(reopened.characters()[2].name == base + " 3");
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("default map names stay unique", "[data][names]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const std::string base = localized(i18n_keys::mapNew);

    {
        store data(user_dir);

        const std::string first = data.map_create().name;
        REQUIRE(first == base);

        const std::string second = data.map_create().name;
        REQUIRE(second == base + " 2");

        const std::string third = data.map_create().name;
        REQUIRE(third == base + " 3");

        REQUIRE(data.maps().size() == 3);
        REQUIRE(data.maps()[2].id == "map_003");
    }

    {
        store reopened(user_dir);
        REQUIRE(reopened.maps().size() == 3);
        REQUIRE(reopened.maps()[1].name == base + " 2");
    }

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("a renamed character frees its default name", "[data][names]") {
    const std::string user_dir = mano::tests::make_temp_dir();
    const std::string base = localized(i18n_keys::characterNew);

    store data(user_dir);
    data.character_create();
    data.character_create();
    data.character_create();

    character &renamed = data.characters()[1];
    renamed.name = "Hina";
    data.character_save(renamed);

    const std::string refilled = data.character_create().name;
    REQUIRE(refilled == base + " 2");

    const std::string advanced = data.character_create().name;
    REQUIRE(advanced == base + " 4");

    REQUIRE(data.characters().size() == 5);

    for (const character &item : data.characters()) {
        REQUIRE_FALSE(data.character_name_taken(item.name, item.id));
    }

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

TEST_CASE("name lookups ignore the entity itself", "[data][names]") {
    const std::string user_dir = mano::tests::make_temp_dir();

    store data(user_dir);

    character &actor = data.character_create();
    actor.name = "Yuki";
    data.character_save(actor);
    const std::string actor_id = actor.id;

    map &level = data.map_create();
    level.name = "Sala";
    data.map_save(level);
    const std::string level_id = level.id;

    REQUIRE(data.character_name_taken("Yuki"));
    REQUIRE(data.character_name_taken(" yuki "));
    REQUIRE(data.character_name_taken("\tYUKI\n"));
    REQUIRE_FALSE(data.character_name_taken("Yui"));
    REQUIRE_FALSE(data.character_name_taken(""));
    REQUIRE_FALSE(data.character_name_taken("   "));

    REQUIRE_FALSE(data.character_name_taken("yuki", actor_id));
    REQUIRE_FALSE(data.character_name_taken(" YUKI ", actor_id));
    REQUIRE(data.character_name_taken("yuki", "char_099"));

    REQUIRE(data.map_name_taken("SALA"));
    REQUIRE(data.map_name_taken(" sala "));
    REQUIRE_FALSE(data.map_name_taken("Hall"));
    REQUIRE_FALSE(data.map_name_taken(""));

    REQUIRE_FALSE(data.map_name_taken("sala", level_id));
    REQUIRE(data.map_name_taken("Sala", "map_099"));

    REQUIRE_FALSE(data.character_name_taken("Sala"));
    REQUIRE_FALSE(data.map_name_taken("Yuki"));

    mano::tests::remove_temp_dir(user_dir);
}

TEST_CASE("importing a package with a taken name is rejected",
          "[data][names][package]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();

    const std::string taken_character = source_dir + "/taken.manocharacter";
    const std::string spaced_character = source_dir + "/spaced.manocharacter";
    const std::string taken_map = source_dir + "/taken.manomap";

    {
        store source(source_dir);
        REQUIRE(source.character_create().id == "char_001");

        character &other = source.character_create();
        REQUIRE(other.id == "char_002");
        other.name = "Alice";
        source.character_save(other);
        REQUIRE(export_character(source, other, taken_character).ok);

        other.name = " alice ";
        source.character_save(other);
        REQUIRE(export_character(source, other, spaced_character).ok);

        REQUIRE(source.map_create().id == "map_001");

        map &other_level = source.map_create();
        REQUIRE(other_level.id == "map_002");
        other_level.name = "Sala";
        source.map_save(other_level);
        REQUIRE(export_map(source, other_level, taken_map).ok);
    }

    store target(target_dir);

    character &actor = target.character_create();
    actor.name = "Alice";
    target.character_save(actor);

    map &level = target.map_create();
    level.name = "Sala";
    target.map_save(level);

    const std::size_t entries_before = entry_count(target_dir);
    std::string imported_id;

    const auto clash =
        import_character(target, taken_character, false, imported_id);

    REQUIRE_FALSE(clash.ok);

    REQUIRE(clash.error ==
            duplicate_message(i18n_keys::errNameDuplicateCharacter, "Alice"));

    REQUIRE(imported_id.empty());

    const auto spaced =
        import_character(target, spaced_character, false, imported_id);

    REQUIRE_FALSE(spaced.ok);

    REQUIRE(spaced.error ==
            duplicate_message(i18n_keys::errNameDuplicateCharacter, " alice "));

    const auto map_clash = import_map(target, taken_map, false, imported_id);

    REQUIRE_FALSE(map_clash.ok);

    REQUIRE(map_clash.error ==
            duplicate_message(i18n_keys::errNameDuplicateMap, "Sala"));

    REQUIRE(target.characters().size() == 1);
    REQUIRE(target.maps().size() == 1);
    REQUIRE_FALSE(file::exists(target.path("characters/char_002")));
    REQUIRE_FALSE(file::exists(target.path("maps/map_002")));
    REQUIRE(entry_count(target_dir) == entries_before);
    REQUIRE_FALSE(staging_leftover(target_dir));

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}

TEST_CASE("importing the same id updates instead of clashing",
          "[data][names][package]") {
    const std::string source_dir = mano::tests::make_temp_dir();
    const std::string target_dir = mano::tests::make_temp_dir();

    const std::string self_path = source_dir + "/self.manocharacter";
    const std::string renamed_path = source_dir + "/renamed.manocharacter";

    {
        store source(source_dir);

        character &actor = source.character_create();
        REQUIRE(actor.id == "char_001");
        actor.name = "Alice";
        source.character_save(actor);
        REQUIRE(export_character(source, actor, self_path).ok);

        actor.name = "Alice Renamed";
        source.character_save(actor);
        REQUIRE(export_character(source, actor, renamed_path).ok);
    }

    store target(target_dir);

    character &actor = target.character_create();
    actor.name = "Alice";
    target.character_save(actor);
    const std::string actor_id = actor.id;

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

    const auto renamed =
        import_character(target, renamed_path, true, imported_id);

    REQUIRE(renamed.ok);

    const std::size_t index = target.character_reload(actor_id);

    REQUIRE(index != SIZE_MAX);
    REQUIRE(target.characters()[index].name == "Alice Renamed");

    mano::tests::remove_temp_dir(source_dir);
    mano::tests::remove_temp_dir(target_dir);
}
