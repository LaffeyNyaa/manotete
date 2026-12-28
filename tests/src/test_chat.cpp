#include <stdexcept>
#include <string>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_client.h"
#include "manotete/engine/online/chat_parser.h"

namespace {
using manotete::engine::online::chat_client;
using manotete::engine::online::chat_message;
using manotete::engine::online::chat_options;
using manotete::engine::online::chat_parser;
using manotete::engine::online::chat_request_body;
using manotete::engine::online::chat_result;
using manotete::engine::online::chat_tool;
using manotete::engine::online::chat_tool_call;
using nlohmann::json;
} // namespace

TEST_CASE("chat request bodies, response parsing and provider validation",
          "[chat]") {
    SECTION("the request body is non-streaming with explicit thinking flags") {
        chat_options options;
        options.provider = "deepseek";
        options.model = "deepseek-chat";
        const json body = json::parse(chat_request_body(options, {}, {}));
        REQUIRE(body.at("model") == "deepseek-chat");
        REQUIRE_FALSE(body.contains("stream"));
        REQUIRE_FALSE(body.contains("stream_options"));
        REQUIRE(body.at("enable_thinking") == true);
        REQUIRE_FALSE(body.contains("thinking_budget"));
        options.thinking_budget = 32000;
        const json budgeted = json::parse(chat_request_body(options, {}, {}));
        REQUIRE(budgeted.at("thinking_budget") == 32000);
    }

    SECTION("the request body keeps the messages and tools wire shape") {
        chat_options options;
        options.model = "deepseek-chat";
        chat_tool tool;
        tool.name = "roll_dice";
        tool.parameters_json = "not-json";
        chat_tool_call call;
        call.id = "call_1";
        call.name = "roll_dice";
        call.arguments = "{\"sides\":12}";
        chat_message turn;
        turn.role = "assistant";
        turn.tool_calls.push_back(call);

        const json body =
            json::parse(chat_request_body(options, {turn}, {tool}));

        REQUIRE(body.at("tools").at(0).at("function").at("name") ==
                "roll_dice");

        REQUIRE(body.at("tools").at(0).at("function").at("parameters").empty());

        REQUIRE(
            body.at("messages").at(0).at("content").get<std::string>().empty());

        REQUIRE(body.at("messages")
                    .at(0)
                    .at("tool_calls")
                    .at(0)
                    .at("function")
                    .at("arguments") == "{\"sides\":12}");
    }

    SECTION("parse_chat_completion reads content, reasoning, tools and usage") {
        const chat_result result = chat_parser::parse(R"({
            "choices": [{
                "finish_reason": "tool_calls",
                "message": {
                    "content": "Hello",
                    "reasoning_content": "Thinking",
                    "tool_calls": [{
                        "id": "call_dice",
                        "function": {
                            "name": "roll_dice",
                            "arguments": "{\"sides\":12}"
                        }
                    }]
                }
            }],
            "usage": {
                "prompt_tokens": 8,
                "completion_tokens": 2,
                "total_tokens": 10,
                "prompt_tokens_details": {"cached_tokens": 4}
            }
        })");

        REQUIRE(result.content == "Hello");
        REQUIRE(result.reasoning == "Thinking");
        REQUIRE(result.finish_reason == "tool_calls");
        REQUIRE(result.tool_calls.size() == 1);
        REQUIRE(result.tool_calls.at(0).name == "roll_dice");
        REQUIRE(result.tool_calls.at(0).arguments == "{\"sides\":12}");
        REQUIRE(result.usage.total_tokens == 10);
        REQUIRE(result.usage.has_cached_tokens);
        REQUIRE(result.usage.cached_tokens == 4);
    }

    SECTION("parse_chat_completion rejects empty, error and malformed bodies") {
        REQUIRE_THROWS(chat_parser::parse(
            R"({"choices": [{"message": {"content": ""}}]})"));

        REQUIRE_THROWS(
            chat_parser::parse(R"({"error": {"message": "bad key"}})"));

        REQUIRE_THROWS(chat_parser::parse("not-json"));
        REQUIRE_THROWS(chat_parser::parse(R"({"choices": []})"));
    }

    SECTION("the chat client rejects an unknown provider") {
        chat_client client;
        chat_options options;
        options.provider = "not-a-provider";
        options.model = "deepseek-chat";
        options.api_key = "key";

        REQUIRE_THROWS_AS(
            client.complete(options, {}, {}, [] { return false; }),
            std::invalid_argument);
    }
}
