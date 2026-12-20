#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/data/model.h"

using namespace manotete::game::data;

TEST_CASE("floor_label names the storey it is given", "[data]") {
    SECTION("whole storeys stay plain") {
        REQUIRE(floor_label(0.0F) == "1F");
        REQUIRE(floor_label(floor_height) == "2F");
        REQUIRE(floor_label(3.0F) == "2F");
        REQUIRE(floor_label(9.0F) == "4F");
        REQUIRE(floor_label(-floor_height) == "B1F");
        REQUIRE(floor_label(-3.0F) == "B1F");
        REQUIRE(floor_label(-6.0F) == "B2F");
        REQUIRE(floor_label(-9.0F) == "B3F");
    }

    SECTION("fractional storeys print one digit like the old format") {
        REQUIRE(floor_label(3.75F) == "2.2F");
        REQUIRE(floor_label(5.25F) == "2.8F");
        REQUIRE(floor_label(1.5F) == "1.5F");
        REQUIRE(floor_label(-1.0F) == "B0.3F");
        REQUIRE(floor_label(-4.5F) == "B1.5F");
    }
}

TEST_CASE("the language tables answer only known languages", "[data]") {
    REQUIRE(tts_code(tts_language::Zh) == std::string_view("zh"));
    REQUIRE(tts_code(tts_language::Ja) == std::string_view("ja"));
    REQUIRE(tts_name(tts_language::Ru) == std::string_view("Russian"));
    REQUIRE_FALSE(tts_name(tts_language::Original).has_value());
}
