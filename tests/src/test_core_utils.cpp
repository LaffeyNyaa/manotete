#include <array>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/hash.h"
#include "manotete/engine/core/utf8.h"

namespace {
using manotete::engine::core::approach;
using manotete::engine::core::ascii_lower;
using manotete::engine::core::ease;
using manotete::engine::core::fnv1a;
using manotete::engine::core::get_u16_le;
using manotete::engine::core::get_u32_le;
using manotete::engine::core::get_u64_le;
using manotete::engine::core::put_u16_le;
using manotete::engine::core::put_u32_le;
using manotete::engine::core::put_u64_le;
using manotete::engine::core::trim_ascii;
using manotete::engine::core::utf8_count;
using manotete::engine::core::utf8_decode;
using manotete::engine::core::utf8_prefix;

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

        utf8_prefix("a\xC3\xA9\xE4\xB8\xAD", 3, out.data(), 4);

        REQUIRE(std::string_view{out.data()} == "a\xC3\xA9");
        REQUIRE(trim_ascii(" \xC3\xA9 ") == "\xC3\xA9");
        REQUIRE(ascii_lower("AB") == "ab");
    }
}

TEST_CASE("the byte codecs round trip little-endian fields", "[core]") {
    SECTION("fields store little-endian and every width round trips") {
        std::array<std::uint8_t, 16> buffer{};

        constexpr std::uint64_t maximum =
            std::numeric_limits<std::uint64_t>::max();

        std::span<std::uint8_t> cells{buffer};

        put_u16_le(cells.data(), 0x1234u);
        put_u32_le(cells.subspan(2).data(), 0x12345678u);
        put_u64_le(cells.subspan(6).data(), 0x0123456789ABCDEFull);

        REQUIRE(buffer.at(0) == 0x34u);
        REQUIRE(get_u16_le(cells.data()) == 0x1234u);
        REQUIRE(get_u32_le(cells.subspan(2).data()) == 0x12345678u);
        REQUIRE(get_u64_le(cells.subspan(6).data()) == 0x0123456789ABCDEFull);

        put_u64_le(buffer.data(), maximum);

        REQUIRE(get_u64_le(buffer.data()) == maximum);
        REQUIRE(buffer.at(7) == 0xFFu);
    }
}

TEST_CASE("fnv1a matches its reference vectors and chains", "[core]") {
    REQUIRE(fnv1a("") == 14695981039346656037ULL);
    REQUIRE(fnv1a("foobar") == 0x85944171f73967e8ULL);
    REQUIRE(fnv1a("bar", fnv1a("foo")) == fnv1a("foobar"));
}

TEST_CASE("approach and ease converge without overshooting", "[core]") {
    SECTION("one step never passes the target") {
        REQUIRE(approach(0.0f, {10.0f, 2.0f}, 0.5f) == Catch::Approx(1.0f));
        REQUIRE(approach(0.0f, {10.0f, 2.0f}, 100.0f) == 10.0f);
        REQUIRE(approach(10.0f, {0.0f, 2.0f}, 100.0f) == 0.0f);
        REQUIRE(approach(5.0f, {9.0f, 100.0f}, 0.0f) == 5.0f);
    }

    SECTION("approach lands on the target") {
        float value = -3.0f;
        bool monotonic = true;

        for (int step = 0; step < 100 && value != 7.5f; ++step) {
            const float next =
                approach(value, {.target = 7.5f, .speed = 60.0f}, 0.016f);

            monotonic = monotonic && next >= value && next <= 7.5f;
            value = next;
        }

        REQUIRE(monotonic);
        REQUIRE(value == 7.5f);
    }

    SECTION("a zero step leaves the eased value where it is") {
        REQUIRE(ease(3.0f, 10.0f, 0.0f, 5.0f) == 3.0f);
    }

    SECTION("ease lands on the target") {
        float value = 0.0f;
        bool monotonic = true;

        for (int step = 0; step < 500 && value != 1.0f; ++step) {
            const float next = ease(value, 1.0f, 0.016f, 4.0f);
            monotonic = monotonic && next >= value && next <= 1.0f;
            value = next;
        }

        REQUIRE(monotonic);
        REQUIRE(value == 1.0f);
    }
}
