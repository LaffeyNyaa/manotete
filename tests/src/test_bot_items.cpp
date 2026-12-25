#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/online/chat.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/tests/test_bots.h"

namespace {
using manotete::engine::online::chat_tool;
using manotete::engine::online::chat_tool_call;
using namespace manotete::game::data;
using namespace manotete::game::net;
using manotete::tests::tool_call;
namespace item = manotete::game::item;
using kinds = std::vector<bot_tool_result_kind>;
using rk = bot_tool_result_kind;

bot_action apply(std::string name, std::string arguments) {
    map level;

    return bot_apply_tool_calls(
        {tool_call(std::move(name), std::move(arguments))}, level, 0,
        {.expressions = {}, .presets = {}});
}
} // namespace

TEST_CASE("bot item tools, arguments and item lists", "[net][bots]") {
    SECTION("item tools are always offered and parse numeric ids") {
        const std::vector<chat_tool> tools = bot_tools(false, {}, false);

        REQUIRE(tools.size() == 7);

        const std::optional<std::uint32_t> good =
            bot_tool_uint_argument(R"({"item":3})", "item");

        REQUIRE(good == std::optional<std::uint32_t>{3U});

        REQUIRE_FALSE(
            bot_tool_uint_argument(R"({"item":0})", "item").has_value());

        REQUIRE_FALSE(
            bot_tool_uint_argument(R"({"item":-1})", "item").has_value());

        REQUIRE_FALSE(
            bot_tool_uint_argument(R"({"item":"3"})", "item").has_value());

        REQUIRE_FALSE(
            bot_tool_uint_argument(R"({"item":3.0})", "item").has_value());

        REQUIRE_FALSE(
            bot_tool_uint_argument(R"({"item":3})", "other").has_value());

        REQUIRE_FALSE(bot_tool_uint_argument("not-json", "item").has_value());
    }

    SECTION("item labels and situational lines name ids and names") {
        item::definition plain;
        plain.id = 7U;
        plain.name = "Key";

        REQUIRE(bot_item_label(plain) == "#7 Key");

        item::definition described = plain;
        described.description = "A rusty\n\tiron key";

        REQUIRE(bot_item_label(described) == "#7 Key - A rusty iron key");

        bot_situation situation;
        situation.scene_name = "Hall";
        situation.held_items = {"#1 Key", "#2 Rope"};
        situation.floor_items = {"#3 Coin"};

        REQUIRE(
            bot_situational_prompt(situation) ==
            "Current scene: Hall. You are alone.\nItems you hold: #1 Key, #2 "
            "Rope.\nItems on the floor here: #3 Coin.");
    }

    SECTION("item tool calls carry parsed values and local failures") {
        const bot_action search = apply("search_item", "{}");
        REQUIRE(search.item_calls.size() == 1U);
        REQUIRE(search.item_calls.at(0).kind == item::action_kind::Search);
        REQUIRE(search.result_kinds == kinds{rk::ItemSearch});

        const bot_action show = apply("show_item", R"({"item":7})");
        REQUIRE(show.item_calls.size() == 1U);
        REQUIRE(show.item_calls.at(0).kind == item::action_kind::Show);
        REQUIRE(show.item_calls.at(0).item == 7U);
        REQUIRE(show.result_kinds == kinds{rk::ItemShow});

        const bot_action give =
            apply("give_item", R"({"item":8,"target":"  Satou  "})");

        REQUIRE(give.item_calls.size() == 1U);
        REQUIRE(give.item_calls.at(0).kind == item::action_kind::Give);
        REQUIRE(give.item_calls.at(0).item == 8U);
        REQUIRE(give.item_calls.at(0).target == "Satou");
        REQUIRE(give.result_kinds == kinds{rk::ItemGive});

        const bot_action drop = apply("drop_item", R"({"item":9})");
        REQUIRE(drop.item_calls.size() == 1U);
        REQUIRE(drop.item_calls.at(0).kind == item::action_kind::Drop);
        REQUIRE(drop.item_calls.at(0).item == 9U);
        REQUIRE(drop.result_kinds == kinds{rk::ItemDrop});

        const bot_action invalid = apply("show_item", R"({"item":"seven"})");
        REQUIRE(invalid.item_calls.empty());
        REQUIRE(invalid.result_kinds == kinds{rk::ItemInvalidId});

        const bot_action missing_target =
            apply("give_item", R"({"item":8,"target":"   "})");

        REQUIRE(missing_target.item_calls.empty());
        REQUIRE(missing_target.result_kinds == kinds{rk::ItemTargetMissing});
    }
}
