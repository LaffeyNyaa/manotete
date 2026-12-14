#include <cstddef>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/protocol.h"
#include "manotete/game/play/room_history_internal.h"

namespace {
using manotete::game::net::chat_capacity;
using manotete::game::play::sanitize_room_text;

/** The bounds the sanitizing enforces, spelled out here so loosening one shows
    up as a failing expectation instead of a quietly adjusted test. */
constexpr std::size_t text_limit = 8 * chat_capacity;

constexpr std::size_t line_limit = 96;

std::string repeated(std::string_view unit, std::size_t times) {
    std::string out;

    for (std::size_t index = 0; index < times; ++index) {
        out.append(unit);
    }

    return out;
}
} // namespace

TEST_CASE("room text sanitizing keeps what the room may hold", "[play]") {
    SECTION("clean text passes through untouched") {
        const std::string_view clean =
            "Hi \xE6\x97\xA5\xE6\x9C\xAC\xEF\xBC\x81\n\xE5\x86\x8D\xE8\xA6\x8B";

        REQUIRE(sanitize_room_text(clean) == clean);
    }

    SECTION("an empty or wholly invisible utterance leaves nothing") {
        REQUIRE(sanitize_room_text("").empty());
        REQUIRE(sanitize_room_text("\n\n\n").empty());
        REQUIRE(sanitize_room_text("\xEF\xBB\xBF\xE2\x80\x8B").empty());
    }

    SECTION("a split sequence is repaired instead of left dangling") {
        const std::string split = "\xE6\x97\xA5\xE6\x97";

        /** The truncated sequence decodes as two stray bytes, and each becomes
           the replacement character, so what reaches the layout always decodes
           whole.
        */
        REQUIRE(sanitize_room_text(split) ==
                "\xE6\x97\xA5\xEF\xBF\xBD\xEF\xBF\xBD");

        REQUIRE(sanitize_room_text("\x80") == "\xEF\xBF\xBD");

        /** A replacement character the speaker really sent stays one character
            instead of multiplying into three more bytes of its own. */
        REQUIRE(sanitize_room_text("\xEF\xBF\xBD") == "\xEF\xBF\xBD");
    }

    SECTION("controls drop, tabs space and breaks normalize") {
        REQUIRE(sanitize_room_text("a\x01\x7F\xE2\x80\xAB b") == "a b");
        REQUIRE(sanitize_room_text("a\tb") == "a b");
        REQUIRE(sanitize_room_text("a\r\nb\rc") == "a\nb\nc");

        REQUIRE(sanitize_room_text("a\xE2\x80\xA8"
                                   "b") == "a\nb");
    }

    SECTION("a run of breaks collapses to one and never sits at either end") {
        REQUIRE(sanitize_room_text("x\n\n\n\ny") == "x\ny");
        REQUIRE(sanitize_room_text("\n\nled") == "led");
        REQUIRE(sanitize_room_text("end\n\n\n") == "end");
    }

    SECTION("a runaway line breaks instead of growing without bound") {
        const std::string long_line((3 * line_limit) + 8, 'a');
        const std::string clean = sanitize_room_text(long_line);

        REQUIRE(clean.size() == long_line.size() + 3);
        REQUIRE(clean.at(line_limit) == '\n');
        REQUIRE(clean.at((2 * line_limit) + 1) == '\n');
        REQUIRE(clean.at((3 * line_limit) + 2) == '\n');
        REQUIRE(clean.back() == 'a');
    }

    SECTION("the total bound stops on a code-point boundary") {
        const std::string emoji = "\xF0\x9F\x98\x80";
        const std::string wide = repeated(emoji, 2 * text_limit);
        const std::string clean = sanitize_room_text(wide);

        REQUIRE(clean.size() <= text_limit);
        REQUIRE(clean.size() + emoji.size() > text_limit);
        REQUIRE(clean.ends_with(emoji));

        const std::string plain =
            sanitize_room_text(repeated("k", 4 * text_limit));

        REQUIRE(plain.size() == text_limit);
    }

    SECTION("sanitizing twice changes nothing further") {
        const std::string leaked =
            "</think:6124c78e>\n\n\n\xEF\xBC\x88\xEF\xBC\x89\xEF\xBC\x89"
            "0123456789\x01\x02\n\xE6\x97";

        const std::string once = sanitize_room_text(leaked);

        REQUIRE(sanitize_room_text(once) == once);
        REQUIRE(once.find("</think:6124c78e>") != std::string::npos);
        REQUIRE(once.find("\n\n") == std::string::npos);
        REQUIRE(once.back() != '\n');
    }
}
