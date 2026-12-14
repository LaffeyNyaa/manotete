#include <cstddef>
#include <optional>
#include <string_view>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/game/data/model.h"
#include "manotete/game/editor/editor.h"

namespace {
using manotete::game::data::character;
using manotete::game::editor::parse_channel_value;
using manotete::game::editor::parse_finite_float;
using manotete::game::editor::preset_index_by_name;

character with_presets() {
    character entry;
    entry.presets.push_back({.name = "Intro", .text = "Hello", .voice = ""});
    entry.presets.push_back({.name = "Reply", .text = "Sure", .voice = ""});
    return entry;
}
} // namespace

TEST_CASE("editor text input rejects malformed values", "[editor][input]") {
    SECTION("a scene number must be one whole finite value") {
        // value_or is the checked access the tidy guard analysis accepts; a
        // Catch macro never proves the optional filled. The sentinel differs
        // from every expected value, so a missing parse still fails.
        REQUIRE(parse_finite_float("1.5").value_or(0.0f) ==
                Catch::Approx(1.5f));

        REQUIRE(parse_finite_float(" -2e2 ").value_or(0.0f) ==
                Catch::Approx(-200.0f));

        REQUIRE_FALSE(parse_finite_float("").has_value());
        REQUIRE_FALSE(parse_finite_float("1e999").has_value());
        REQUIRE_FALSE(parse_finite_float("nan").has_value());
    }

    SECTION("a theme color channel stays a byte value") {
        REQUIRE(parse_channel_value("255").value_or(0) == 255);
        REQUIRE(parse_channel_value(" 0255 ").value_or(0) == 255);
        REQUIRE_FALSE(parse_channel_value("").has_value());
        REQUIRE_FALSE(parse_channel_value("256").has_value());
        REQUIRE_FALSE(parse_channel_value("-1").has_value());
    }

    SECTION("a running preset voice import follows the preset name") {
        const character entry = with_presets();
        REQUIRE(preset_index_by_name(entry, "Intro").value_or(SIZE_MAX) == 0);
        REQUIRE_FALSE(preset_index_by_name(entry, "Renamed").has_value());
        REQUIRE_FALSE(preset_index_by_name(character{}, "Reply").has_value());
    }
}
