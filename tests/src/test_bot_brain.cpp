#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/online/chat.h"
#include "manotete/game/data/model.h"
#include "manotete/game/net/bot_brain.h"

namespace {

using manotete::engine::online::chat_message;
using manotete::engine::online::chat_tool;
using manotete::engine::online::chat_tool_call;
using manotete::engine::online::chat_usage;
using manotete::game::data::gender_kind;
using manotete::game::data::map;
using manotete::game::data::tts_tone;
using manotete::game::net::bot_action;
using manotete::game::net::bot_apply_tool_calls;
using manotete::game::net::bot_compression_messages;
using manotete::game::net::bot_context_needs_compression;
using manotete::game::net::bot_gender_word;
using manotete::game::net::bot_heard_text;
using manotete::game::net::bot_path_to_scene;
using manotete::game::net::bot_present_label;
using manotete::game::net::bot_situational_prompt;
using manotete::game::net::bot_system_prompt;
using manotete::game::net::bot_thinking_budget;
using manotete::game::net::bot_tone_from_token;
using manotete::game::net::bot_tool_argument;
using manotete::game::net::bot_tool_result_kind;
using manotete::game::net::bot_tools;
using manotete::game::net::bot_transcript_text;

chat_tool_call tool_call(std::string name, std::string arguments) {
    chat_tool_call result;
    result.name = std::move(name);
    result.arguments = std::move(arguments);
    return result;
}

map test_map() {
    map map_data;
    map_data.scene_add("a", 0.0f, 0.0f, 0.0f, 0.0f);
    map_data.scene_add("b", 0.0f, 0.0f, 0.0f, 0.0f);
    map_data.scene_add("c", 0.0f, 0.0f, 0.0f, 0.0f);
    map_data.scene_add("d", 0.0f, 0.0f, 0.0f, 0.0f);
    map_data.scene_add_adjacent(0, 1);
    map_data.scene_add_adjacent(1, 2);
    return map_data;
}

bot_action apply(std::string name, std::string arguments, const map &map_data,
                 std::vector<std::string> expressions = {}) {
    return bot_apply_tool_calls(
        {tool_call(std::move(name), std::move(arguments))}, map_data, 0,

        std::move(expressions));
}

chat_message message(std::string role, std::string content = {}) {
    chat_message result;
    result.role = std::move(role);
    result.content = std::move(content);
    return result;
}

} // namespace

TEST_CASE("the system prompt is one fixed instruction plus the persona",
          "[net][bots]") {
    REQUIRE(
        bot_system_prompt("Miko", "A shrine keeper.", gender_kind::Female) ==
        "You are a character in the game world, and you play Miko. You are "
        "female. Your replies are treated directly as your speech; you "
        "cannot speak while the speech cooldown is active. Your speech is "
        "perceived by everyone in the current scene as text. When the room "
        "synthesizes voices, everyone in the current scene hears it too, and "
        "the sound carries to everyone within earshot in nearby scenes. You "
        "can call tools regardless of the speech cooldown. Your speech is "
        "spoken dialogue only: never narrate facial expressions, gestures, "
        "actions or inner thoughts, and never put anything in parentheses or "
        "brackets; say everything out loud as plain spoken sentences. Say "
        "exactly one sentence per reply; you will be prompted again after "
        "each delivered utterance, so continue longer thoughts over your "
        "following replies. Never speak to yourself: you never answer or "
        "continue your own utterances, and you only speak when somebody else "
        "can perceive you.\n\n"
        "Your persona is as follows:\n\n---\nA shrine keeper.\n---");
}

TEST_CASE("the gender sentence uses one fixed English word", "[net][bots]") {
    const std::array<
        std::tuple<gender_kind, std::string_view, std::string_view>, 3>
        words{{{gender_kind::Female, "female", "Alice"},
               {gender_kind::Male, "male", "Bob"},
               {gender_kind::Other, "other", "Rin"}}};

    for (const auto &[gender, word, name] : words) {
        REQUIRE(bot_gender_word(gender) == word);

        REQUIRE(bot_present_label(name, gender) ==
                std::string(name) + " (" + std::string(word) + ")");

        const std::string prompt =
            bot_system_prompt("Miko", "A shrine keeper.", gender);

        REQUIRE(prompt.find("and you play Miko. You are " + std::string(word) +
                            ". Your replies") != std::string::npos);
    }
}

TEST_CASE("the system prompt embeds the world background only when it exists",
          "[net][bots]") {
    const std::string plain =
        bot_system_prompt("Miko", "A shrine keeper.", gender_kind::Female);

    REQUIRE(bot_system_prompt("Miko", "A shrine keeper.", gender_kind::Female,
                              "") == plain);

    const std::string with_background = bot_system_prompt(
        "Miko", "A shrine keeper.", gender_kind::Female, "A haunted shrine.");

    REQUIRE(with_background.starts_with(plain));

    REQUIRE(with_background ==
            plain + "\n\nThe world background is as follows:\n\n---\n"
                    "A haunted shrine.\n---");
}

TEST_CASE("the situational prompt names the scene and the company",
          "[net][bots]") {
    REQUIRE(bot_situational_prompt("Hall", {}) ==
            "Current scene: Hall. You are alone.");

    REQUIRE(bot_situational_prompt("Hall", {"Alice", "Bob"}) ==
            "Current scene: Hall. Present here: Alice, Bob.");

    REQUIRE(bot_situational_prompt("Hall", {"Alice"}, true) ==
            "Current scene: Hall. Present here: Alice.");

    REQUIRE(bot_situational_prompt(

                "Hall", {bot_present_label("Alice", gender_kind::Female),
                         bot_present_label("Bob", gender_kind::Male)}) ==

            "Current scene: Hall. Present here: Alice (female), Bob (male).");

    REQUIRE(bot_situational_prompt("Hall", {}, true) ==
            "Current scene: Hall. Nobody is in this scene, but people nearby "
            "can hear you.");
}

TEST_CASE("a heard utterance carries its speaker prefix", "[net][bots]") {
    REQUIRE(bot_heard_text("Alice", "hi") == "Alice: hi");
    REQUIRE(bot_heard_text("", "You are alone.") == "You are alone.");
}

TEST_CASE("the tool list offers only the tools the room can satisfy",
          "[net][bots]") {
    const std::vector<chat_tool> tools =
        bot_tools({"b", "c"}, {"Happy", "Angry"}, true);

    REQUIRE(tools.size() == 5);
    REQUIRE(tools[0].name == "move_to_adjacent_scene");
    REQUIRE(tools[1].name == "query_path_to_scene");
    REQUIRE(tools[2].name == "switch_expression");
    REQUIRE(tools[3].name == "set_delivery_tone");
    REQUIRE(tools[4].name == "do_nothing");

    REQUIRE(tools[0].description.ends_with("Adjacent scenes: b, c"));

    REQUIRE(
        tools[2].description.ends_with("Available expressions: Happy, Angry"));

    REQUIRE(tools[3].description.ends_with(
        "Available tones: happy, sad, angry, gentle, excited, fearful"));

    const nlohmann::json move = nlohmann::json::parse(tools[0].parameters_json);

    REQUIRE(move["type"] == "object");
    REQUIRE(move["properties"]["scene"]["type"] == "string");
    REQUIRE(move["required"] == nlohmann::json::array({"scene"}));

    const nlohmann::json tone = nlohmann::json::parse(tools[3].parameters_json);

    REQUIRE(tone["type"] == "object");
    REQUIRE(tone["properties"]["tone"]["type"] == "string");

    REQUIRE(tone["properties"]["tone"]["enum"] ==
            nlohmann::json::array(
                {"happy", "sad", "angry", "gentle", "excited", "fearful"}));

    REQUIRE_FALSE(tone.contains("required"));

    REQUIRE(nlohmann::json::parse(tools[4].parameters_json) ==
            nlohmann::json::parse(R"({"type":"object","properties":{}})"));

    const std::vector<chat_tool> bare = bot_tools({"b"}, {}, false);

    REQUIRE(bare.size() == 3);
    REQUIRE(bare[0].name == "move_to_adjacent_scene");
    REQUIRE(bare[1].name == "query_path_to_scene");
    REQUIRE(bare[2].name == "do_nothing");

    const std::vector<chat_tool> expressions_only =
        bot_tools({"b"}, {"Happy"}, false);

    REQUIRE(expressions_only.size() == 4);
    REQUIRE(expressions_only[2].name == "switch_expression");
    REQUIRE(expressions_only[3].name == "do_nothing");

    const std::vector<chat_tool> tone_only = bot_tools({"b"}, {}, true);

    REQUIRE(tone_only.size() == 4);
    REQUIRE(tone_only[2].name == "set_delivery_tone");
    REQUIRE(tone_only[3].name == "do_nothing");

    const std::vector<chat_tool> room_only = bot_tools({}, {}, false);

    REQUIRE(room_only.size() == 2);
    REQUIRE(room_only[0].name == "query_path_to_scene");
    REQUIRE(room_only[1].name == "do_nothing");

    const std::vector<chat_tool> no_move = bot_tools({}, {"Happy"}, true);

    REQUIRE(no_move.size() == 4);
    REQUIRE(no_move[0].name == "query_path_to_scene");
    REQUIRE(no_move[1].name == "switch_expression");
    REQUIRE(no_move[2].name == "set_delivery_tone");
    REQUIRE(no_move[3].name == "do_nothing");
}

TEST_CASE("tool calls apply the room actions they ask for", "[net][bots]") {
    const map map_data = test_map();

    struct tool_case {
        std::string name;
        std::string arguments;
        std::vector<std::string> expressions;
        bool move;
        std::int32_t scene;
        bool expression;
        std::uint32_t expression_index;
        bool noop;
        std::string result;
        bot_tool_result_kind kind;
        std::vector<std::string> params;
    };

    const std::vector<tool_case> cases{{"move_to_adjacent_scene",
                                        R"({"scene":"  B  "})",
                                        {},

                                        true,
                                        1,
                                        false,
                                        0,
                                        false,
                                        "You moved to b.",
                                        bot_tool_result_kind::Moved,
                                        {"b"}},

                                       {"move_to_adjacent_scene",
                                        R"({"scene":"c"})",
                                        {},

                                        false,
                                        0,
                                        false,
                                        0,
                                        false,
                                        "That scene is not adjacent to you.",
                                        bot_tool_result_kind::NotAdjacent,
                                        {}},

                                       {"move_to_adjacent_scene",
                                        R"({"scene":"z"})",
                                        {},

                                        false,
                                        0,
                                        false,
                                        0,
                                        false,
                                        "Unknown scene.",
                                        bot_tool_result_kind::UnknownScene,
                                        {}},

                                       {"query_path_to_scene",
                                        R"({"scene":"c"})",
                                        {},

                                        false,
                                        0,
                                        false,
                                        0,
                                        false,
                                        "The path is: b, c.",
                                        bot_tool_result_kind::PathFound,
                                        {"b, c"}},

                                       {"query_path_to_scene",
                                        R"({"scene":"a"})",
                                        {},

                                        false,
                                        0,
                                        false,
                                        0,
                                        false,
                                        "You are already in a.",
                                        bot_tool_result_kind::AlreadyThere,
                                        {"a"}},

                                       {"query_path_to_scene",
                                        R"({"scene":"d"})",
                                        {},

                                        false,
                                        0,
                                        false,
                                        0,
                                        false,
                                        "No path leads to d.",
                                        bot_tool_result_kind::PathNone,
                                        {"d"}},

                                       {"switch_expression",
                                        R"({"expression":"Happy"})",
                                        {"Happy", "Angry"},

                                        false,
                                        0,
                                        true,
                                        0,
                                        false,
                                        "Your expression is now Happy.",
                                        bot_tool_result_kind::ExpressionSet,
                                        {"Happy"}},

                                       {"switch_expression",
                                        R"({"expression":"Sad"})",
                                        {"Happy", "Angry"},

                                        false,
                                        0,
                                        false,
                                        0,
                                        false,
                                        "Unknown expression.",
                                        bot_tool_result_kind::UnknownExpression,
                                        {}},

                                       {"do_nothing",
                                        "{}",
                                        {},

                                        false,
                                        0,
                                        false,
                                        0,
                                        true,
                                        "You do nothing.",
                                        bot_tool_result_kind::Nothing,
                                        {}},

                                       {"move_to_adjacent_scene",
                                        "not-json",
                                        {},

                                        false,
                                        0,
                                        false,
                                        0,
                                        false,
                                        "Unknown scene.",
                                        bot_tool_result_kind::UnknownScene,
                                        {}},

                                       {"switch_expression",
                                        "not-json",
                                        {"Happy"},

                                        false,
                                        0,
                                        false,
                                        0,
                                        false,
                                        "Unknown expression.",
                                        bot_tool_result_kind::UnknownExpression,
                                        {}},

                                       {"teleport_home",
                                        "{}",
                                        {},

                                        false,
                                        0,
                                        false,
                                        0,
                                        false,
                                        "Unknown tool.",
                                        bot_tool_result_kind::UnknownTool,
                                        {"teleport_home"}}};

    for (const tool_case &data : cases) {
        const bot_action action =
            bot_apply_tool_calls({tool_call(data.name, data.arguments)},

                                 map_data, 0, data.expressions);

        REQUIRE(action.move == data.move);
        REQUIRE(action.scene == data.scene);
        REQUIRE(action.expression == data.expression);
        REQUIRE(action.expression_index == data.expression_index);
        REQUIRE(action.noop == data.noop);
        REQUIRE(action.results == std::vector<std::string>{data.result});

        REQUIRE(action.result_kinds ==
                std::vector<bot_tool_result_kind>{data.kind});

        REQUIRE(action.result_params == data.params);
    }

    const bot_action composed = bot_apply_tool_calls(

        {tool_call("move_to_adjacent_scene", R"({"scene":"b"})"),
         tool_call("switch_expression", R"({"expression":"Angry"})")},

        map_data, 0, {"Happy", "Angry"});

    REQUIRE(composed.move);
    REQUIRE(composed.scene == 1);
    REQUIRE(composed.expression);
    REQUIRE(composed.expression_index == 1);

    REQUIRE(composed.results ==

            std::vector<std::string>{"You moved to b.",
                                     "Your expression is now Angry."});

    REQUIRE(composed.result_kinds == std::vector<bot_tool_result_kind>{
                                         bot_tool_result_kind::Moved,
                                         bot_tool_result_kind::ExpressionSet});

    REQUIRE(composed.result_params == std::vector<std::string>{"b", "Angry"});
}

TEST_CASE("the tone tool sets, clears and rejects tones", "[net][bots]") {
    const map map_data = test_map();

    struct tone_case {
        std::string arguments;
        bool tone_set;
        tts_tone tone;
        std::string result;
        bot_tool_result_kind kind;
    };

    const std::vector<tone_case> cases{
        {R"({"tone":"happy"})", true, tts_tone::Happy, "Tone set to happy.",
         bot_tool_result_kind::ToneSet},

        {"{}", true, tts_tone::Default, "Tone cleared.",
         bot_tool_result_kind::ToneCleared},

        {R"({"tone":"singing"})", false, tts_tone::Default,
         "Unknown tone. Available tones: happy, sad, angry, gentle, excited, "
         "fearful.",
         bot_tool_result_kind::UnknownTone}};

    for (const tone_case &data : cases) {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("set_delivery_tone", data.arguments)}, map_data, 0, {});

        REQUIRE(action.tone_set == data.tone_set);
        REQUIRE(action.tone == data.tone);
        REQUIRE(action.results == std::vector<std::string>{data.result});

        REQUIRE(action.result_kinds ==
                std::vector<bot_tool_result_kind>{data.kind});
    }

    REQUIRE(apply("set_delivery_tone", "{}", map_data).result_params ==
            std::vector<std::string>{""});

    const bot_action empty =
        apply("set_delivery_tone", R"({"tone":""})", map_data);

    REQUIRE(empty.tone_set);
    REQUIRE(empty.tone == tts_tone::Default);

    REQUIRE(apply("set_delivery_tone", R"({"tone":"singing"})", map_data)
                .result_params.empty());
}

TEST_CASE("only a listed tone token names a tone", "[net][bots]") {
    REQUIRE(bot_tone_from_token("happy") == tts_tone::Happy);
    REQUIRE(bot_tone_from_token("fearful") == tts_tone::Fearful);
    REQUIRE(bot_tone_from_token("") == tts_tone::Default);
    REQUIRE(bot_tone_from_token("singing") == tts_tone::Default);
}

TEST_CASE("the tool argument reads the one string a call carries",
          "[net][bots]") {
    REQUIRE(bot_tool_argument(R"({"scene":"b"})", "scene") == "b");
    REQUIRE(bot_tool_argument(R"({"scene":"b"})", "expression") == "");
    REQUIRE(bot_tool_argument(R"({"scene":42})", "scene") == "");
    REQUIRE(bot_tool_argument("not-json", "scene") == "");
    REQUIRE(bot_tool_argument("", "scene") == "");
}

TEST_CASE("the scene path walks the adjacency graph", "[net][bots]") {
    const map map_data = test_map();

    REQUIRE(bot_path_to_scene(map_data, 0, 2) ==
            std::vector<std::int32_t>{1, 2});

    REQUIRE(bot_path_to_scene(map_data, 2, 0) ==
            std::vector<std::int32_t>{1, 0});

    REQUIRE(bot_path_to_scene(map_data, 0, 3).empty());
    REQUIRE(bot_path_to_scene(map_data, 0, 0).empty());
    REQUIRE(bot_path_to_scene(map_data, 0, 99).empty());
    REQUIRE(bot_path_to_scene(map_data, -1, 0).empty());
}

TEST_CASE("the thinking budget depends on the model", "[net][bots]") {
    REQUIRE(bot_thinking_budget("qwen4-max") == 0);
    REQUIRE(bot_thinking_budget("Qwen4-Max") == 200000);
    REQUIRE(bot_thinking_budget("deepseek-chat") == 200000);
    REQUIRE(bot_thinking_budget("") == 200000);
}

TEST_CASE("compression starts past the token threshold", "[net][bots]") {
    chat_usage usage;
    usage.total_tokens = 200000;
    REQUIRE_FALSE(bot_context_needs_compression(usage));

    usage.total_tokens = 200001;
    REQUIRE(bot_context_needs_compression(usage));
}

TEST_CASE("the transcript serializes one line per provider message",
          "[net][bots]") {
    chat_message called = message("assistant");

    called.tool_calls.push_back(
        tool_call("move_to_adjacent_scene", R"({"scene":"b"})"));

    REQUIRE(bot_transcript_text({message("system", "Be polite."),
                                 message("user", "Alice says: hi"),
                                 message("assistant", "Hello there."), called,
                                 message("tool", "You moved to b.")}) ==

            "[system] Be polite.\n"
            "Alice says: hi\n"
            "You said: Hello there.\n"
            "You called move_to_adjacent_scene({\"scene\":\"b\"})\n"
            "Tool result: You moved to b.");
}

TEST_CASE("the compression call carries the instruction and the transcript",
          "[net][bots]") {
    const chat_message heard = message("user", "Alice says: hi");

    const std::vector<chat_message> messages =
        bot_compression_messages({heard});

    REQUIRE(messages.size() == 2);
    REQUIRE(messages[0].role == "system");

    REQUIRE(messages[0].content ==
            "You summarize roleplay conversations. Write a compact "
            "third-person summary that keeps every fact another character "
            "would notice: who is where, what happened, what was said and by "
            "whom, in the order it happened. Keep the language the "
            "conversation used.");

    REQUIRE(messages[1].role == "user");
    REQUIRE(messages[1].content == bot_transcript_text({heard}));
}
