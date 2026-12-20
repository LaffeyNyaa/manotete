#include <cstddef>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/online/chat.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/tests/test_bots.h"
#include "manotete/tests/test_text.h"

namespace {
using manotete::engine::online::chat_tool_call;
using namespace manotete::game::data;
using namespace manotete::game::net;
using manotete::tests::repeated;
using manotete::tests::tool_call;
using kinds = std::vector<bot_tool_result_kind>;
using params = std::vector<std::string>;
using rk = bot_tool_result_kind;

bot_action apply_with(const std::vector<std::string> &presets,
                      const std::vector<chat_tool_call> &calls) {
    map level;

    return bot_apply_tool_calls(calls, level, 0,
                                {.expressions = {}, .presets = presets});
}
} // namespace

TEST_CASE("bot memo and preset tool calls", "[net][bots]") {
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
