#include <cstdint>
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
    entry.presets.push_back({"Intro", "Hello", ""});
    entry.presets.push_back({"Reply", "Sure", ""});
    return entry;
}

} // namespace

TEST_CASE("a scene number must be one whole finite value", "[editor][input]") {
    const std::optional<float> plain = parse_finite_float("1.5");
    const std::optional<float> trimmed = parse_finite_float(" -2e2 ");
    REQUIRE(plain.has_value());
    REQUIRE(plain.value() == Catch::Approx(1.5f));
    REQUIRE(trimmed.has_value());
    REQUIRE(trimmed.value() == Catch::Approx(-200.0f));

    REQUIRE_FALSE(parse_finite_float("").has_value());
    REQUIRE_FALSE(parse_finite_float("1e999").has_value());
    REQUIRE_FALSE(parse_finite_float("12abc").has_value());
    REQUIRE_FALSE(parse_finite_float("inf").has_value());
    REQUIRE_FALSE(parse_finite_float("nan").has_value());
}

TEST_CASE("a theme color channel stays a byte value", "[editor][input]") {
    REQUIRE(parse_channel_value("0").value() == 0);
    REQUIRE(parse_channel_value("255").value() == 255);
    REQUIRE(parse_channel_value(" 0255 ").value() == 255);

    REQUIRE_FALSE(parse_channel_value("").has_value());
    REQUIRE_FALSE(parse_channel_value("256").has_value());
    REQUIRE_FALSE(parse_channel_value("12a").has_value());
    REQUIRE_FALSE(parse_channel_value("-1").has_value());
}

TEST_CASE("a running preset voice import follows the preset name",
          "[editor][preset]") {
    const character entry = with_presets();
    REQUIRE(preset_index_by_name(entry, "Intro") == 0);
    REQUIRE(preset_index_by_name(entry, "Reply") == 1);
    REQUIRE(preset_index_by_name(entry, "Renamed") == SIZE_MAX);
    REQUIRE(preset_index_by_name(character{}, "Reply") == SIZE_MAX);
}
