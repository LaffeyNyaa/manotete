#include <cstddef>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "mano/engine/online/chat.h"
#include "mano/engine/online/chat_accumulator.h"
#include "mano/engine/online/chat_client.h"

namespace {

using mano::engine::online::chat_accumulator;
using mano::engine::online::chat_client;
using mano::engine::online::chat_message;
using mano::engine::online::chat_options;
using mano::engine::online::chat_result;
using mano::engine::online::chat_tool;
using mano::engine::online::chat_tool_call;

constexpr std::string_view frame_reasoning_start =
    "data: {\"choices\":[{\"delta\":{\"reasoning_content\":\"Thin\"}}]}\n\n";

constexpr std::string_view frame_reasoning_end =
    "data: {\"choices\":[{\"delta\":{\"reasoning_content\":\"king...\"}}]}\n\n";

constexpr std::string_view frame_content_start =
    "data: {\"choices\":[{\"delta\":{\"content\":\"Hello\"}}]}\n\n";

constexpr std::string_view frame_content_end =
    "data: {\"choices\":[{\"delta\":{\"content\":\" world\"}}]}\n\n";

constexpr std::string_view frame_tool_open_dice =
    "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,"
    "\"id\":\"call_dice\",\"type\":\"function\",\"function\":{\"name\":"
    "\"roll_dice\",\"arguments\":\"{\\\"sides\"}}]}}]}\n\n";

constexpr std::string_view frame_tool_open_weather =
    "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":1,"
    "\"id\":\"call_weather\",\"type\":\"function\",\"function\":{\"name\":"
    "\"get_weather\",\"arguments\":\"{\\\"city\\\"\"}}]}}]}\n\n";

constexpr std::string_view frame_tool_args_dice =
    "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,"
    "\"function\":{\"arguments\":\"\\\":12}\"}}]}}]}\n\n";

constexpr std::string_view frame_tool_args_weather =
    "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":1,"
    "\"function\":{\"arguments\":\":\\\"Paris\\\"}\"}}]}}]}\n\n";

constexpr std::string_view frame_finish =
    "data: {\"choices\":[{\"delta\":{},\"finish_reason\":\"tool_calls\"}]}\n\n";

constexpr std::string_view frame_usage =
    "data: {\"choices\":[],\"usage\":{\"prompt_tokens\":120,"
    "\"completion_tokens\":45,\"total_tokens\":165,"
    "\"prompt_tokens_details\":{\"cached_tokens\":64}}}\n\n";

constexpr std::string_view frame_usage_cache_hit =
    "data: {\"choices\":[],\"usage\":{\"prompt_tokens\":10,"
    "\"completion_tokens\":5,\"total_tokens\":15,"
    "\"prompt_cache_hit_tokens\":7}}\n\n";

constexpr std::string_view frame_usage_both =
    "data: {\"choices\":[],\"usage\":{\"prompt_tokens\":10,"
    "\"completion_tokens\":5,\"total_tokens\":15,"
    "\"prompt_cache_hit_tokens\":99,"
    "\"prompt_tokens_details\":{\"cached_tokens\":3}}}\n\n";

constexpr std::string_view frame_usage_plain =
    "data: {\"choices\":[],\"usage\":{\"prompt_tokens\":8,"
    "\"completion_tokens\":2,\"total_tokens\":10}}\n\n";

constexpr std::string_view frame_reasoning_field_a =
    "data: {\"choices\":[{\"delta\":{\"reasoning\":\"step \"}}]}\n\n";

constexpr std::string_view frame_reasoning_field_b =
    "data: {\"choices\":[{\"delta\":{\"reasoning\":\"one\"}}]}\n\n";

constexpr std::string_view frame_done = "data: [DONE]\n\n";

std::string joined(std::initializer_list<std::string_view> frames) {
    std::string text;

    for (const std::string_view frame : frames) {
        text += frame;
    }

    return text;
}

std::string completed_stream() {
    return joined({frame_reasoning_start, frame_reasoning_end,
                   frame_content_start, frame_content_end, frame_tool_open_dice,
                   frame_tool_open_weather, frame_tool_args_dice,
                   frame_tool_args_weather, frame_finish, frame_usage,
                   frame_done});
}

std::string unfinished_stream() {
    return joined({frame_reasoning_start, frame_reasoning_end,
                   frame_content_start, frame_content_end, frame_tool_open_dice,
                   frame_tool_open_weather, frame_tool_args_dice,
                   frame_tool_args_weather, frame_finish, frame_usage});
}

void check_full_result(const chat_accumulator &accumulator) {
    const chat_result &result = accumulator.result();

    REQUIRE(result.reasoning == "Thinking...");
    REQUIRE(result.content == "Hello world");
    REQUIRE(result.finish_reason == "tool_calls");

    REQUIRE(result.tool_calls.size() == 2);

    REQUIRE(result.tool_calls[0].id == "call_dice");
    REQUIRE(result.tool_calls[0].name == "roll_dice");
    REQUIRE(result.tool_calls[0].arguments == "{\"sides\":12}");

    REQUIRE(result.tool_calls[1].id == "call_weather");
    REQUIRE(result.tool_calls[1].name == "get_weather");
    REQUIRE(result.tool_calls[1].arguments == "{\"city\":\"Paris\"}");

    REQUIRE(result.usage.prompt_tokens == 120);
    REQUIRE(result.usage.completion_tokens == 45);
    REQUIRE(result.usage.total_tokens == 165);
    REQUIRE(result.usage.has_cached_tokens);
    REQUIRE(result.usage.cached_tokens == 64);
}

} // namespace

TEST_CASE("chat_accumulator merges one streamed completion", "[chat]") {
    SECTION("one feed") {
        chat_accumulator accumulator;
        accumulator.feed(completed_stream());

        check_full_result(accumulator);
        REQUIRE(accumulator.done());

        accumulator.feed(frame_content_start);

        REQUIRE(accumulator.result().content == "Hello world");
    }

    SECTION("byte-by-byte split") {
        chat_accumulator accumulator;
        const std::string frames = completed_stream();

        for (const char byte : frames) {
            accumulator.feed(std::string_view(&byte, 1));
        }

        check_full_result(accumulator);
        REQUIRE(accumulator.done());
    }

    SECTION("small chunk split") {
        chat_accumulator accumulator;
        const std::string frames = completed_stream();

        for (std::size_t offset = 0; offset < frames.size(); offset += 5) {
            accumulator.feed(std::string_view(frames).substr(offset, 5));
        }

        check_full_result(accumulator);
        REQUIRE(accumulator.done());
    }

    SECTION("done turns true only at the terminator") {
        chat_accumulator accumulator;
        accumulator.feed(unfinished_stream());

        REQUIRE_FALSE(accumulator.done());

        accumulator.feed(frame_done);

        REQUIRE(accumulator.done());
        check_full_result(accumulator);
    }
}

TEST_CASE("chat_accumulator reads cached tokens from both usage shapes",
          "[chat]") {
    SECTION("deepseek prompt_cache_hit_tokens fallback") {
        chat_accumulator accumulator;

        accumulator.feed(
            joined({frame_reasoning_start, frame_usage_cache_hit, frame_done}));

        const chat_result &result = accumulator.result();

        REQUIRE(result.reasoning == "Thin");
        REQUIRE(result.usage.prompt_tokens == 10);
        REQUIRE(result.usage.completion_tokens == 5);
        REQUIRE(result.usage.total_tokens == 15);
        REQUIRE(result.usage.has_cached_tokens);
        REQUIRE(result.usage.cached_tokens == 7);
    }

    SECTION("prompt_tokens_details wins over prompt_cache_hit_tokens") {
        chat_accumulator accumulator;
        accumulator.feed(joined({frame_usage_both, frame_done}));

        REQUIRE(accumulator.result().usage.has_cached_tokens);
        REQUIRE(accumulator.result().usage.cached_tokens == 3);
    }

    SECTION("usage without cache info leaves the flag false") {
        chat_accumulator accumulator;
        accumulator.feed(joined({frame_usage_plain, frame_done}));

        REQUIRE_FALSE(accumulator.result().usage.has_cached_tokens);
        REQUIRE(accumulator.result().usage.cached_tokens == 0);
    }
}

TEST_CASE("chat_accumulator tolerates the reasoning field name", "[chat]") {
    chat_accumulator accumulator;

    accumulator.feed(
        joined({frame_reasoning_field_a, frame_reasoning_field_b, frame_done}));

    REQUIRE(accumulator.result().reasoning == "step one");
    REQUIRE(accumulator.result().content.empty());
    REQUIRE(accumulator.done());
}

TEST_CASE("chat_request_body builds the OpenAI-compatible wire shape",
          "[chat]") {
    chat_options options;
    options.provider = "deepseek";
    options.model = "deepseek-chat";

    SECTION("thinking flag and budget") {
        options.thinking = false;
        options.thinking_budget = 0;

        const nlohmann::json body =
            nlohmann::json::parse(chat_request_body(options, {}, {}));

        REQUIRE(body["model"] == "deepseek-chat");
        REQUIRE(body["stream"] == true);
        REQUIRE(body["stream_options"]["include_usage"] == true);
        REQUIRE(body["enable_thinking"] == false);
        REQUIRE_FALSE(body.contains("thinking_budget"));
        REQUIRE_FALSE(body.contains("tools"));

        options.thinking = true;
        options.thinking_budget = 2048;

        const nlohmann::json budgeted =
            nlohmann::json::parse(chat_request_body(options, {}, {}));

        REQUIRE(budgeted["enable_thinking"] == true);
        REQUIRE(budgeted["thinking_budget"] == 2048);
    }

    SECTION("tools serialize with parsed parameters") {
        chat_tool tool;
        tool.name = "roll_dice";
        tool.description = "Rolls one die.";

        tool.parameters_json =
            R"({"type":"object","properties":)"
            R"({"sides":{"type":"integer"}},"required":["sides"]})";

        const nlohmann::json body =
            nlohmann::json::parse(chat_request_body(options, {}, {tool}));

        REQUIRE(body["tools"].size() == 1);
        REQUIRE(body["tools"][0]["type"] == "function");
        REQUIRE(body["tools"][0]["function"]["name"] == "roll_dice");

        REQUIRE(body["tools"][0]["function"]["description"] ==
                "Rolls one die.");

        const nlohmann::json &parameters =
            body["tools"][0]["function"]["parameters"];

        REQUIRE(parameters["type"] == "object");
        REQUIRE(parameters["properties"]["sides"]["type"] == "integer");
        REQUIRE(parameters["required"].size() == 1);
    }

    SECTION("broken parameters fall back to an empty schema") {
        chat_tool tool;
        tool.name = "broken";
        tool.parameters_json = "not-json";

        const nlohmann::json body =
            nlohmann::json::parse(chat_request_body(options, {}, {tool}));

        REQUIRE(body["tools"][0]["function"]["parameters"].is_object());
        REQUIRE(body["tools"][0]["function"]["parameters"].empty());
    }

    SECTION("assistant and tool messages") {
        chat_message user;
        user.role = "user";
        user.content = "Roll please";

        chat_tool_call call;
        call.id = "call_1";
        call.name = "roll_dice";
        call.arguments = "{\"sides\":12}";

        chat_message assistant;
        assistant.role = "assistant";
        assistant.tool_calls.push_back(call);

        chat_message tool;
        tool.role = "tool";
        tool.tool_call_id = "call_1";
        tool.content = "12";

        const nlohmann::json body = nlohmann::json::parse(
            chat_request_body(options, {user, assistant, tool}, {}));

        REQUIRE(body["messages"].size() == 3);

        REQUIRE(body["messages"][0]["role"] == "user");
        REQUIRE(body["messages"][0]["content"] == "Roll please");
        REQUIRE_FALSE(body["messages"][0].contains("tool_calls"));

        REQUIRE(body["messages"][1]["role"] == "assistant");
        REQUIRE(body["messages"][1]["content"] == "");

        const nlohmann::json &assistant_call =
            body["messages"][1]["tool_calls"][0];

        REQUIRE(body["messages"][1]["tool_calls"].size() == 1);
        REQUIRE(assistant_call["id"] == "call_1");
        REQUIRE(assistant_call["type"] == "function");
        REQUIRE(assistant_call["function"]["name"] == "roll_dice");
        REQUIRE(assistant_call["function"]["arguments"] == "{\"sides\":12}");

        REQUIRE(body["messages"][2]["role"] == "tool");
        REQUIRE(body["messages"][2]["tool_call_id"] == "call_1");
        REQUIRE(body["messages"][2]["content"] == "12");
    }
}

TEST_CASE("chat_client rejects unknown providers", "[chat]") {
    chat_client client;

    chat_options options;
    options.provider = "not-a-provider";
    options.model = "deepseek-chat";
    options.api_key = "key";

    REQUIRE_THROWS_AS(
        client.complete(options, {}, {}, [] { return false; }, {}, {}),

        std::invalid_argument);
}
