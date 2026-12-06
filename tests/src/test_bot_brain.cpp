#include <cstdint>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "mano/engine/online/chat.h"

#include "mano/game/data/model.h"
#include "mano/game/net/bot_brain.h"

namespace {

using mano::engine::online::chat_message;
using mano::engine::online::chat_tool;
using mano::engine::online::chat_tool_call;
using mano::engine::online::chat_usage;
using mano::game::data::gender_kind;
using mano::game::data::map;
using mano::game::data::tts_tone;
using mano::game::net::bot_action;
using mano::game::net::bot_apply_tool_calls;
using mano::game::net::bot_compression_messages;
using mano::game::net::bot_context_needs_compression;
using mano::game::net::bot_gender_word;
using mano::game::net::bot_heard_text;
using mano::game::net::bot_path_to_scene;
using mano::game::net::bot_present_label;
using mano::game::net::bot_situational_prompt;
using mano::game::net::bot_system_prompt;
using mano::game::net::bot_thinking_budget;
using mano::game::net::bot_tone_from_token;
using mano::game::net::bot_tool_argument;
using mano::game::net::bot_tool_result_kind;
using mano::game::net::bot_tools;
using mano::game::net::bot_transcript_text;

chat_tool_call tool_call(std::string name, std::string arguments) {
    chat_tool_call result;
    result.name = std::move(name);
    result.arguments = std::move(arguments);
    return result;
}

/** A linear map a - b - c plus the unlinked d, the smallest graph that
    exercises every path answer. */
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

} // namespace

TEST_CASE("the system prompt is one fixed instruction plus the persona",
          "[net][bots]") {
    REQUIRE(
        bot_system_prompt("Miko", "A shrine keeper.", gender_kind::Female) ==
        "You are a character in the game world, and you play Miko. You are "
        "female. Your "
        "replies are treated directly as your speech; you cannot speak "
        "while the speech cooldown is active. Your speech is perceived by "
        "everyone in the current scene as text. When the room synthesizes "
        "voices, everyone in the current scene hears it too, and the sound "
        "carries to everyone within earshot in nearby scenes. You can call "
        "tools regardless of the speech cooldown. Your speech is spoken "
        "dialogue only: never narrate facial expressions, gestures, "
        "actions or inner thoughts, and never put anything in parentheses "
        "or brackets; say everything out loud as plain spoken sentences. "
        "Say exactly one sentence per reply; you will be prompted again "
        "after each delivered utterance, so continue longer thoughts over "
        "your following replies. Never speak to yourself: you never answer "
        "or continue your own utterances, and you only speak when somebody "
        "else can perceive you.\n\n"
        "Your persona is as follows:\n\n---\nA shrine keeper.\n---");
}

TEST_CASE("the gender sentence uses one fixed English word", "[net][bots]") {
    const std::string female =
        bot_system_prompt("Miko", "A shrine keeper.", gender_kind::Female);

    const std::string male =
        bot_system_prompt("Miko", "A shrine keeper.", gender_kind::Male);

    const std::string other =
        bot_system_prompt("Miko", "A shrine keeper.", gender_kind::Other);

    REQUIRE(female.find("and you play Miko. You are female. Your replies") !=
            std::string::npos);

    REQUIRE(male.find("and you play Miko. You are male. Your replies") !=
            std::string::npos);

    REQUIRE(other.find("and you play Miko. You are other. Your replies") !=
            std::string::npos);

    REQUIRE(bot_gender_word(gender_kind::Female) == "female");
    REQUIRE(bot_gender_word(gender_kind::Male) == "male");
    REQUIRE(bot_gender_word(gender_kind::Other) == "other");

    REQUIRE(bot_present_label("Alice", gender_kind::Female) ==
            "Alice (female)");

    REQUIRE(bot_present_label("Bob", gender_kind::Male) == "Bob (male)");
    REQUIRE(bot_present_label("Rin", gender_kind::Other) == "Rin (other)");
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
}

TEST_CASE("the situational prompt reports nearby listeners instead of silence",
          "[net][bots]") {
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
    const std::vector<chat_tool> tools = bot_tools({"Happy", "Angry"}, true);

    REQUIRE(tools.size() == 5);
    REQUIRE(tools[0].name == "move_to_adjacent_scene");
    REQUIRE(tools[1].name == "query_path_to_scene");
    REQUIRE(tools[2].name == "switch_expression");
    REQUIRE(tools[3].name == "set_delivery_tone");
    REQUIRE(tools[4].name == "do_nothing");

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

    const nlohmann::json noop = nlohmann::json::parse(tools[4].parameters_json);

    REQUIRE(noop ==
            nlohmann::json::parse(R"({"type":"object","properties":{}})"));

    const std::vector<chat_tool> bare = bot_tools({}, false);

    REQUIRE(bare.size() == 3);
    REQUIRE(bare[0].name == "move_to_adjacent_scene");
    REQUIRE(bare[1].name == "query_path_to_scene");
    REQUIRE(bare[2].name == "do_nothing");

    const std::vector<chat_tool> expressions_only = bot_tools({"Happy"}, false);

    REQUIRE(expressions_only.size() == 4);
    REQUIRE(expressions_only[2].name == "switch_expression");
    REQUIRE(expressions_only[3].name == "do_nothing");

    const std::vector<chat_tool> tone_only = bot_tools({}, true);

    REQUIRE(tone_only.size() == 4);
    REQUIRE(tone_only[2].name == "set_delivery_tone");
    REQUIRE(tone_only[3].name == "do_nothing");
}

TEST_CASE("tool calls apply the room actions they ask for", "[net][bots]") {
    const map map_data = test_map();

    SECTION("an adjacent move resolves folded names") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("move_to_adjacent_scene", R"({"scene":"  B  "})")},

            map_data, 0, {});

        REQUIRE(action.move);
        REQUIRE(action.scene == 1);
        REQUIRE(action.results == std::vector<std::string>{"You moved to b."});

        REQUIRE(action.result_kinds ==
                std::vector<bot_tool_result_kind>{bot_tool_result_kind::Moved});

        REQUIRE(action.result_params == std::vector<std::string>{"b"});
    }

    SECTION("a non-adjacent scene is refused without moving") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("move_to_adjacent_scene", R"({"scene":"c"})")}, map_data,

            0, {});

        REQUIRE_FALSE(action.move);

        REQUIRE(action.results ==
                std::vector<std::string>{"That scene is not adjacent to you."});

        REQUIRE(action.result_kinds == std::vector<bot_tool_result_kind>{
                                           bot_tool_result_kind::NotAdjacent});

        REQUIRE(action.result_params.empty());
    }

    SECTION("an unknown scene is refused without moving") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("move_to_adjacent_scene", R"({"scene":"z"})")}, map_data,

            0, {});

        REQUIRE_FALSE(action.move);
        REQUIRE(action.results == std::vector<std::string>{"Unknown scene."});

        REQUIRE(action.result_kinds == std::vector<bot_tool_result_kind>{
                                           bot_tool_result_kind::UnknownScene});

        REQUIRE(action.result_params.empty());
    }

    SECTION("a path query lists the scenes between the two ends") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("query_path_to_scene", R"({"scene":"c"})")}, map_data, 0,

            {});

        REQUIRE(action.results ==
                std::vector<std::string>{"The path is: b, c."});

        REQUIRE(action.result_kinds == std::vector<bot_tool_result_kind>{
                                           bot_tool_result_kind::PathFound});

        REQUIRE(action.result_params == std::vector<std::string>{"b, c"});
    }

    SECTION("a path query to the standing scene reports already there") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("query_path_to_scene", R"({"scene":"a"})")}, map_data, 0,

            {});

        REQUIRE(action.results ==
                std::vector<std::string>{"You are already in a."});

        REQUIRE(action.result_kinds == std::vector<bot_tool_result_kind>{
                                           bot_tool_result_kind::AlreadyThere});

        REQUIRE(action.result_params == std::vector<std::string>{"a"});
    }

    SECTION("an unreachable target says so") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("query_path_to_scene", R"({"scene":"d"})")}, map_data, 0,

            {});

        REQUIRE(action.results ==
                std::vector<std::string>{"No path leads to d."});

        REQUIRE(action.result_kinds == std::vector<bot_tool_result_kind>{
                                           bot_tool_result_kind::PathNone});

        REQUIRE(action.result_params == std::vector<std::string>{"d"});
    }

    SECTION("an expression switch applies by name") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("switch_expression", R"({"expression":"Happy"})")},

            map_data, 0, {"Happy", "Angry"});

        REQUIRE(action.expression);
        REQUIRE(action.expression_index == 0);

        REQUIRE(action.results ==
                std::vector<std::string>{"Your expression is now Happy."});

        REQUIRE(action.result_kinds ==
                std::vector<bot_tool_result_kind>{
                    bot_tool_result_kind::ExpressionSet});

        REQUIRE(action.result_params == std::vector<std::string>{"Happy"});
    }

    SECTION("an unknown expression is refused") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("switch_expression", R"({"expression":"Sad"})")},

            map_data, 0, {"Happy", "Angry"});

        REQUIRE_FALSE(action.expression);

        REQUIRE(action.results ==
                std::vector<std::string>{"Unknown expression."});

        REQUIRE(action.result_kinds ==
                std::vector<bot_tool_result_kind>{
                    bot_tool_result_kind::UnknownExpression});

        REQUIRE(action.result_params.empty());
    }

    SECTION("doing nothing is an explicit action") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("do_nothing", "{}")}, map_data, 0, {});

        REQUIRE(action.noop);
        REQUIRE(action.results == std::vector<std::string>{"You do nothing."});

        REQUIRE(action.result_kinds == std::vector<bot_tool_result_kind>{
                                           bot_tool_result_kind::Nothing});

        REQUIRE(action.result_params.empty());
    }

    SECTION("several calls compose and report in call order") {
        const bot_action action = bot_apply_tool_calls(

            {tool_call("move_to_adjacent_scene", R"({"scene":"b"})"),
             tool_call("switch_expression", R"({"expression":"Angry"})")},

            map_data, 0, {"Happy", "Angry"});

        REQUIRE(action.move);
        REQUIRE(action.scene == 1);
        REQUIRE(action.expression);
        REQUIRE(action.expression_index == 1);
        REQUIRE(action.results.size() == 2);
        REQUIRE(action.results[0] == "You moved to b.");
        REQUIRE(action.results[1] == "Your expression is now Angry.");

        REQUIRE(action.result_kinds ==
                std::vector<bot_tool_result_kind>{
                    bot_tool_result_kind::Moved,
                    bot_tool_result_kind::ExpressionSet});

        REQUIRE(action.result_params == std::vector<std::string>{"b", "Angry"});
    }

    SECTION("broken arguments fail their one call without throwing") {
        const bot_action moved = bot_apply_tool_calls(
            {tool_call("move_to_adjacent_scene", "not-json")}, map_data, 0, {});

        REQUIRE(moved.results == std::vector<std::string>{"Unknown scene."});

        REQUIRE(moved.result_kinds == std::vector<bot_tool_result_kind>{
                                          bot_tool_result_kind::UnknownScene});

        REQUIRE(moved.result_params.empty());

        const bot_action switched =
            bot_apply_tool_calls({tool_call("switch_expression", "not-json")},

                                 map_data, 0, {"Happy"});

        REQUIRE(switched.results ==
                std::vector<std::string>{"Unknown expression."});

        REQUIRE(switched.result_kinds ==
                std::vector<bot_tool_result_kind>{
                    bot_tool_result_kind::UnknownExpression});

        REQUIRE(switched.result_params.empty());
    }

    SECTION("an unknown tool is refused") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("teleport_home", "{}")}, map_data, 0, {});

        REQUIRE(action.results == std::vector<std::string>{"Unknown tool."});

        REQUIRE(action.result_kinds == std::vector<bot_tool_result_kind>{
                                           bot_tool_result_kind::UnknownTool});

        REQUIRE(action.result_params ==
                std::vector<std::string>{"teleport_home"});
    }
}

TEST_CASE("the tone tool sets, clears and rejects tones", "[net][bots]") {
    const map map_data = test_map();

    SECTION("a listed tone becomes the action's tone") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("set_delivery_tone", R"({"tone":"happy"})")}, map_data,

            0, {});

        REQUIRE(action.tone_set);
        REQUIRE(action.tone == tts_tone::Happy);

        REQUIRE(action.results ==
                std::vector<std::string>{"Tone set to happy."});

        REQUIRE(action.result_kinds == std::vector<bot_tool_result_kind>{
                                           bot_tool_result_kind::ToneSet});
    }

    SECTION("omitting the tone clears it") {
        const bot_action omitted = bot_apply_tool_calls(
            {tool_call("set_delivery_tone", "{}")}, map_data, 0, {});

        REQUIRE(omitted.tone_set);
        REQUIRE(omitted.tone == tts_tone::Default);

        REQUIRE(omitted.results == std::vector<std::string>{"Tone cleared."});

        REQUIRE(omitted.result_kinds == std::vector<bot_tool_result_kind>{
                                            bot_tool_result_kind::ToneCleared});

        REQUIRE(omitted.result_params == std::vector<std::string>{""});

        const bot_action empty = bot_apply_tool_calls(
            {tool_call("set_delivery_tone", R"({"tone":""})")}, map_data, 0,

            {});

        REQUIRE(empty.tone_set);
        REQUIRE(empty.tone == tts_tone::Default);
    }

    SECTION("an unlisted tone is refused and the action stays untouched") {
        const bot_action action = bot_apply_tool_calls(
            {tool_call("set_delivery_tone", R"({"tone":"singing"})")}, map_data,

            0, {});

        REQUIRE_FALSE(action.tone_set);
        REQUIRE(action.tone == tts_tone::Default);

        REQUIRE(action.results ==
                std::vector<std::string>{
                    "Unknown tone. Available tones: happy, sad, angry, gentle, "
                    "excited, fearful."});

        REQUIRE(action.result_kinds == std::vector<bot_tool_result_kind>{
                                           bot_tool_result_kind::UnknownTone});

        REQUIRE(action.result_params.empty());
    }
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

    const std::vector<std::int32_t> forward = bot_path_to_scene(map_data, 0, 2);

    REQUIRE(forward == std::vector<std::int32_t>{1, 2});

    const std::vector<std::int32_t> back = bot_path_to_scene(map_data, 2, 0);

    REQUIRE(back == std::vector<std::int32_t>{1, 0});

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
    chat_message system;
    system.role = "system";
    system.content = "Be polite.";

    chat_message heard;
    heard.role = "user";
    heard.content = "Alice says: hi";

    chat_message said;
    said.role = "assistant";
    said.content = "Hello there.";

    chat_message called;
    called.role = "assistant";

    called.tool_calls.push_back(
        tool_call("move_to_adjacent_scene", R"({"scene":"b"})"));

    chat_message tool;
    tool.role = "tool";
    tool.content = "You moved to b.";

    REQUIRE(bot_transcript_text({system, heard, said, called, tool}) ==
            "[system] Be polite.\n"
            "Alice says: hi\n"
            "You said: Hello there.\n"
            "You called move_to_adjacent_scene({\"scene\":\"b\"})\n"
            "Tool result: You moved to b.");
}

TEST_CASE("the compression call carries the instruction and the transcript",
          "[net][bots]") {
    chat_message heard;
    heard.role = "user";
    heard.content = "Alice says: hi";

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
