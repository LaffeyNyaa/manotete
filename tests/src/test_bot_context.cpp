#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/online/chat.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/bot_brain.h"

namespace {
using manotete::engine::online::chat_tool_call;
using namespace manotete::game::data;
using namespace manotete::game::net;
using kinds = std::vector<bot_tool_result_kind>;
using params = std::vector<std::string>;
using rk = bot_tool_result_kind;

constexpr std::string_view smile = "\xF0\x9F\x98\x80";
constexpr std::string_view three_byte = "ab\xE6\x96\x87\xEF\xBC\x81";

constexpr std::string_view four_byte = "\xF0\x9F\x98\x80"
                                       "tail";

constexpr std::string_view bare_unit = "\x80"
                                       "abc";

std::string repeated(std::string_view unit, std::size_t count) {
    std::string text;
    text.reserve(unit.size() * count);

    for (std::size_t index = 0; index < count; ++index) {
        text += unit;
    }

    return text;
}

chat_tool_call tool_call(std::string name, std::string arguments) {
    chat_tool_call result;
    result.name = std::move(name);
    result.arguments = std::move(arguments);
    return result;
}

bot_action apply_with(const std::vector<std::string> &presets,
                      const std::vector<chat_tool_call> &calls) {
    map level;

    return bot_apply_tool_calls(calls, level, 0,
                                {.expressions = {}, .presets = presets});
}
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

    SECTION("the memo replaces, truncates at a boundary and clears") {
        const bot_action saved =
            apply_with({}, {tool_call("set_memo", R"({"memo":"keep this"})")});

        REQUIRE(saved.memo_set);
        REQUIRE(saved.memo == "keep this");
        REQUIRE(saved.result_kinds == kinds{rk::MemoSet});
        REQUIRE(saved.result_params == params{""});

        const bot_action replaced =
            apply_with({}, {
                               tool_call("set_memo", R"({"memo":"first"})"),
                               tool_call("set_memo", R"({"memo":"second"})"),
                           });

        REQUIRE(replaced.memo == "second");
        REQUIRE(replaced.result_kinds == kinds{rk::MemoSet, rk::MemoSet});

        const std::string note = repeated("<think>x</think>", 300);

        const bot_action long_note = apply_with(
            {}, {tool_call("set_memo", R"({"memo":")" + note + R"("})")});

        REQUIRE(long_note.memo.size() == bot_memo_bytes);
        REQUIRE(long_note.result_kinds == kinds{rk::MemoTruncated});

        const std::string wide = repeated("\xE6\x96\x87", 1400);

        const bot_action clipped = apply_with(
            {}, {tool_call("set_memo", R"({"memo":")" + wide + R"("})")});

        REQUIRE(clipped.memo.size() == 3999);
        REQUIRE(bot_text_valid_utf8(clipped.memo));
        REQUIRE(clipped.result_kinds == kinds{rk::MemoTruncated});

        const bot_action cleared =
            apply_with({}, {tool_call("set_memo", R"({"memo":""})")});

        REQUIRE(cleared.memo_set);
        REQUIRE(cleared.memo.empty());
        REQUIRE(cleared.result_kinds == kinds{rk::MemoCleared});

        const bot_action absent = apply_with({}, {tool_call("set_memo", "{}")});

        REQUIRE(absent.result_kinds == kinds{rk::MemoCleared});
    }

    SECTION("preset calls resolve against the character's own list") {
        const std::vector<std::string> names{"Alpha", "Beta"};

        const bot_action known = apply_with(
            names, {tool_call("speak_preset", R"({"preset":"Beta"})")});

        REQUIRE(known.preset);
        REQUIRE(known.preset_index == 1);
        REQUIRE(known.result_kinds == kinds{rk::PresetSpoken});
        REQUIRE(known.result_params == params{"Beta"});

        const bot_action unknown = apply_with(
            names, {tool_call("speak_preset", R"({"preset":"Gamma"})")});

        REQUIRE_FALSE(unknown.preset);
        REQUIRE(unknown.result_kinds == kinds{rk::UnknownPreset});

        const bot_action twice = apply_with(
            names, {
                       tool_call("speak_preset", R"({"preset":"Alpha"})"),
                       tool_call("speak_preset", R"({"preset":"Beta"})"),
                   });

        REQUIRE(twice.preset_index == 1);

        REQUIRE(twice.result_kinds ==
                kinds{rk::PresetReplaced, rk::PresetSpoken});

        const bot_action bare = apply_with(
            {}, {tool_call("speak_preset", R"({"preset":"Alpha"})")});

        REQUIRE_FALSE(bare.preset);
        REQUIRE(bare.result_kinds == kinds{rk::UnknownPreset});
    }
}
