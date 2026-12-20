#include <cstddef>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include "manotete/game/net/bot_brain.h"

namespace {
using namespace manotete::game::net;

constexpr std::string_view smile = "\xF0\x9F\x98\x80";
constexpr std::string_view three_byte = "ab\xE6\x96\x87\xEF\xBC\x81";

constexpr std::string_view four_byte = "\xF0\x9F\x98\x80"
                                       "tail";

constexpr std::string_view bare_unit = "\x80"
                                       "abc";
} // namespace

TEST_CASE("bot content cleaning and utf8 guards", "[net][bots]") {
    SECTION("paired blocks go and plain text stays") {
        const bot_content_cleaning pair =
            bot_sanitize_content(R"(answer <think>hidden </think> done)");

        REQUIRE(pair.text == "answer  done");
        REQUIRE(pair.stripped);

        const bot_content_cleaning case_folded =
            bot_sanitize_content(R"(<THINK>x</THINK>  b )");

        REQUIRE(case_folded.text == "b");
        REQUIRE(case_folded.stripped);

        const bot_content_cleaning plain =
            bot_sanitize_content(R"(plain <b>text</b> (aside))");

        REQUIRE(plain.text == R"(plain <b>text</b> (aside))");
        REQUIRE_FALSE(plain.stripped);
    }

    SECTION("an unclosed opener swallows the tail") {
        const bot_content_cleaning open =
            bot_sanitize_content(R"(shown <think>and the rest)");

        REQUIRE(open.text == "shown");
        REQUIRE(open.stripped);

        const bot_content_cleaning cut = bot_sanitize_content(R"(a <thinkb)");

        REQUIRE(cut.text == "a");
        REQUIRE(cut.stripped);
    }

    SECTION("a lost opener leaves only what follows the last closer") {
        const bot_content_cleaning incident = bot_sanitize_content(
            R"(？ </think:6124c78e>我需要回答当前用户消息。</think:6124c78e>最终答案。)");

        REQUIRE(incident.text == "最终答案。");
        REQUIRE(incident.stripped);

        const bot_content_cleaning single =
            bot_sanitize_content(R"(h</think>speech)");

        REQUIRE(single.text == "speech");
        REQUIRE(single.stripped);

        const bot_content_cleaning cut = bot_sanitize_content(R"(a </thinkb)");

        REQUIRE(cut.text == R"(a </thinkb)");
        REQUIRE_FALSE(cut.stripped);
    }

    SECTION("several blocks leave their surroundings trimmed") {
        const bot_content_cleaning many = bot_sanitize_content(
            R"(

one <think>a</think> two <think>b</think>

)");

        REQUIRE(many.text == "one  two");
        REQUIRE(many.stripped);

        const bot_content_cleaning empty =
            bot_sanitize_content(R"(<think>all reasoning</think>)");

        REQUIRE(empty.text.empty());
        REQUIRE(empty.stripped);
    }

    SECTION("the utf8 prefix cuts only at code-point boundaries") {
        REQUIRE(bot_utf8_prefix(three_byte, 4) == "ab");
        REQUIRE(bot_utf8_prefix(three_byte, 5) == three_byte.substr(0, 5));
        REQUIRE(bot_utf8_prefix(three_byte, 8) == three_byte);
        REQUIRE(bot_utf8_prefix(four_byte, 4) == smile);
        REQUIRE(bot_utf8_prefix(four_byte, 3).empty());
        REQUIRE(bot_utf8_prefix(three_byte, 0).empty());
        REQUIRE(bot_utf8_prefix("hello world", 99) == "hello world");
        REQUIRE(bot_utf8_prefix(bare_unit, 3).empty());
    }

    SECTION("validity rejects broken tails, bare units and overlong forms") {
        REQUIRE(bot_text_valid_utf8(""));
        REQUIRE(bot_text_valid_utf8("plain ascii"));
        REQUIRE(bot_text_valid_utf8(three_byte));
        REQUIRE(bot_text_valid_utf8(four_byte));
        REQUIRE(bot_text_valid_utf8("\xEF\xBF\xBD"));
        REQUIRE_FALSE(bot_text_valid_utf8("a\xE6\x96"));
        REQUIRE_FALSE(bot_text_valid_utf8(bare_unit));
        REQUIRE_FALSE(bot_text_valid_utf8("\xC0\x80"));
        REQUIRE_FALSE(bot_text_valid_utf8("\xE0\x80\x80"));
        REQUIRE_FALSE(bot_text_valid_utf8("\xF5\x80\x80\x80"));
        REQUIRE_FALSE(bot_text_valid_utf8("\xED\xA0\x80"));
    }
}
