#include <array>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/utf8.h"

namespace {
using manotete::engine::core::ascii_lower;
using manotete::engine::core::trim_ascii;
using manotete::engine::core::utf8;
using manotete::engine::core::utf8_count;
using manotete::engine::core::utf8_decode;
using manotete::engine::core::utf8_next;
using manotete::engine::core::utf8_previous;
using manotete::engine::core::utf8_step;

constexpr char32_t replacement = U'\uFFFD';
} // namespace

TEST_CASE("utf8 text advances by whole code points", "[core]") {
    SECTION("valid, malformed, counted and prefixed text") {
        REQUIRE(utf8_decode("A", 0).code == U'A');
        REQUIRE(utf8_decode("\xE4\xB8\xAD", 0).code == U'\u4E2D');
        REQUIRE(utf8_decode("\xF0\x9F\x98\x80", 0).length == 4);
        REQUIRE(utf8_decode("\xC3", 0).code == replacement);
        REQUIRE(utf8_decode("\xC0\x80", 0).code == replacement);
        REQUIRE(utf8_decode("\xED\xA0\x80", 0).code == replacement);
        REQUIRE(utf8_decode("\xF4\x90\x80\x80", 0).code == replacement);
        REQUIRE(utf8_decode("\xE4\xB8", 0).length == 1);
        REQUIRE(utf8_count("a\xC3\xA9\xE4\xB8\xAD") == 3);
        REQUIRE(utf8_count(std::string_view{}) == 0);
        std::array<char, 8> out{};

        utf8::utf8_prefix("a\xC3\xA9\xE4\xB8\xAD", 3, out.data(), 4);

        REQUIRE(std::string_view{out.data()} == "a\xC3\xA9");
        REQUIRE(trim_ascii(" \xC3\xA9 ") == "\xC3\xA9");
        REQUIRE(ascii_lower("AB") == "ab");
    }

    SECTION("a malformed sequence never stalls the walk") {
        REQUIRE(utf8_next(std::string_view{}, 0) == 0);
        REQUIRE(utf8_next("\xE4\xB8", 0) == 2);
        REQUIRE(utf8_step("\xE4\xB8") == 1);
        REQUIRE(utf8_step("\xC0\x80") == 2);
        REQUIRE(utf8_count("\xC0\x80") == 1);
        REQUIRE(utf8_previous("\xE4\xB8\xAD", 3) == 0);
    }

    SECTION("append writes a replacement for what it cannot encode") {
        std::string text;

        utf8::utf8_append(text, static_cast<char32_t>(0xD800));
        utf8::utf8_append(text, static_cast<char32_t>(0x110000));
        utf8::utf8_append(text, U'\u4E2D');

        REQUIRE(text == "\xEF\xBF\xBD\xEF\xBF\xBD\xE4\xB8\xAD");
    }
}
