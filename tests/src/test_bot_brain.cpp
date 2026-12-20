#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "manotete/engine/online/chat.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/bot_brain.h"

namespace {
using manotete::engine::online::chat_message;
using manotete::engine::online::chat_tool_call;
using namespace manotete::game::data;
using namespace manotete::game::net;
using kinds = std::vector<bot_tool_result_kind>;
using rk = bot_tool_result_kind;

chat_tool_call tool_call(std::string name, std::string arguments) {
    chat_tool_call result;
    result.name = std::move(name);
    result.arguments = std::move(arguments);
    return result;
}

map test_map() {
    map level;

    for (const char *name : {"a", "b", "c", "d"}) {
        level.scene_add(name, {.position = {0.0F, 0.0F, 0.0F}, .yaw = 0.0F});
    }

    level.scene_add_adjacent(0, 1);
    level.scene_add_adjacent(1, 2);
    return level;
}

bot_action apply(std::string name, std::string arguments, const map &level,
                 const std::vector<std::string> &expressions = {}) {
    return bot_apply_tool_calls(
        {tool_call(std::move(name), std::move(arguments))}, level, 0,
        {.expressions = expressions, .presets = {}});
}
} // namespace

TEST_CASE("bot prompts, tools and tool call application", "[net][bots]") {
    SECTION("the prompt, the background and the offered tool list") {
        const std::string plain =
            bot_system_prompt("Miko", "A keeper.", gender_kind::Female);

        REQUIRE(plain.starts_with("You are a character in the game world, and "
                                  "you play Miko. You are female."));

        REQUIRE(bot_system_prompt("Miko", "A keeper.", gender_kind::Female,
                                  "A shrine.") ==
                plain + "\n\nThe world background is as follows:\n\n---\nA "
                        "shrine.\n---");

        REQUIRE(bot_tools(true, {"Happy", "Angry"}, true).size() == 6);

        REQUIRE(
            bot_tools(true, {"Happy", "Angry"}, true, {"Greeting"}).size() ==
            7);

        REQUIRE(bot_tools(false, {}, false).size() == 3);
    }

    SECTION("the situational prompt names the scene, the company and itself") {
        bot_situation situation;
        situation.scene_name = "Hall";

        REQUIRE(bot_situational_prompt(situation) ==
                "Current scene: Hall. You are alone.");

        situation.present_names = {"Alice", "Bob"};

        REQUIRE(bot_situational_prompt(situation) ==
                "Current scene: Hall. Present here: Alice, Bob.");

        situation.present_names.clear();
        situation.nearby_listeners = true;

        REQUIRE(bot_situational_prompt(situation) ==
                "Current scene: Hall. Nobody is in this scene, but people "
                "nearby can hear you.");

        situation.nearby_listeners = false;
        situation.adjacent_names = {"Garden", "Attic"};
        situation.expression = "Happy";
        situation.tone = "gentle";
        situation.memo = "Remember the key";

        REQUIRE(bot_situational_prompt(situation) ==
                "Current scene: Hall. You are alone.\nAdjacent scenes: "
                "Garden, Attic.\nYour current expression: Happy.\nYour "
                "current delivery tone: gentle.\nYour memo: Remember the "
                "key. This note is yours alone: nobody else can see it, and "
                "it stays until you change it.");
    }

    SECTION("tool calls apply the room actions they ask for") {
        const map level = test_map();
        const std::string move = "move_to_adjacent_scene";
        REQUIRE(apply(move, R"({"scene":"  B  "})", level).scene == 1);

        REQUIRE(apply(move, "not-json", level).result_kinds ==
                kinds{rk::UnknownScene});

        REQUIRE(apply("switch_expression", R"({"expression":"Sad"})", level,
                      {"Happy"})
                    .result_kinds == kinds{rk::UnknownExpression});

        REQUIRE(apply("do_nothing", "{}", level).noop);

        const bot_action composed = bot_apply_tool_calls(
            {
                tool_call(move, R"({"scene":"b"})"),
                tool_call("switch_expression", R"({"expression":"Angry"})"),
            },
            level, 0, {.expressions = {"Happy", "Angry"}, .presets = {}});

        REQUIRE(composed.expression_index == 1);
        REQUIRE(composed.result_kinds == kinds{rk::Moved, rk::ExpressionSet});
    }

    SECTION("tones, paths, budgets and the transcript") {
        const map level = test_map();

        REQUIRE(apply("set_delivery_tone", R"({"tone":"happy"})", level).tone ==
                tts_tone::Happy);

        REQUIRE(apply("set_delivery_tone", "{}", level).tone ==
                tts_tone::Default);

        REQUIRE(bot_tone_from_token("sad") == tts_tone::Sad);
        REQUIRE(bot_tone_token(tts_tone::Gentle) == "gentle");
        REQUIRE(bot_tone_token(tts_tone::Default).empty());

        REQUIRE(bot_tool_argument(R"({"scene":"b"})", "scene") == "b");

        REQUIRE(bot_path_to_scene(level, 0, 2) ==
                std::vector<std::int32_t>{1, 2});

        REQUIRE(bot_thinking_budget("qwen4-max") == 0);
        REQUIRE(bot_thinking_budget("deepseek-chat") == 32000);

        REQUIRE(bot_media_needs_resolve("", "voices/a.ogg"));

        REQUIRE_FALSE(
            bot_media_needs_resolve("C:/cache/a.ogg", "voices/a.ogg"));

        REQUIRE_FALSE(bot_media_needs_resolve("", ""));

        REQUIRE(!bot_context_needs_compression(100000));
        REQUIRE(bot_context_needs_compression(100001));

        const chat_message heard{
            .role = "user",
            .content = "hi",
            .tool_call_id = {},
            .tool_calls = {},
        };

        REQUIRE(bot_transcript_text({heard}) == "hi");
    }
}
