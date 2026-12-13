#include <cstddef>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_accumulator.h"
#include "manotete/engine/online/chat_client.h"

namespace {
using manotete::engine::online::chat_accumulator;
using manotete::engine::online::chat_client;
using manotete::engine::online::chat_message;
using manotete::engine::online::chat_options;
using manotete::engine::online::chat_result;
using manotete::engine::online::chat_tool;
using manotete::engine::online::chat_tool_call;
using nlohmann::json;

std::string frame(const std::string &data) { return "data: " + data + "\n\n"; }

std::string frames(std::initializer_list<std::string> values) {
    std::string text;

    for (const std::string &value : values) {
        text += value;
    }

    return text;
}

std::string completed_stream() {
    return frames({
        frame(R"({"choices":[{"delta":{"reasoning_content":"Thinking..."}}]})"),
        frame(R"({"choices":[{"delta":{"content":"Hello world"}}]})"),
        frame(R"({"choices":[{"delta":{"tool_calls":[{"index":0,"id":)"
              R"("call_dice","function":{"name":"roll_dice",)"
              R"("arguments":"{\"sides\""}}]}}]})"),
        frame(R"({"choices":[{"delta":{"tool_calls":[{"index":0,)"
              R"("function":{"arguments":":12}"}}]}}]})"),
        frame(R"({"choices":[{"delta":{},"finish_reason":"tool_calls"}]})"),
        frame(R"({"choices":[],"usage":{"prompt_tokens":8,)"
              R"("completion_tokens":2,"total_tokens":10}})"),
        std::string("data: [DONE]\n\n"),
    });
}
} // namespace

TEST_CASE("chat streaming, request bodies and provider validation", "[chat]") {
    SECTION("the chat accumulator merges one streamed completion") {
        const std::string stream = completed_stream();
        chat_accumulator accumulator;
        accumulator.feed(stream);
        const chat_result &result = accumulator.result();
        REQUIRE(result.reasoning == "Thinking...");
        REQUIRE(result.content == "Hello world");
        REQUIRE(result.finish_reason == "tool_calls");
        REQUIRE(result.tool_calls.size() == 1);
        REQUIRE(result.tool_calls.at(0).name == "roll_dice");
        REQUIRE(result.tool_calls.at(0).arguments == "{\"sides\":12}");
        REQUIRE(result.usage.total_tokens == 10);
        REQUIRE(accumulator.done());
        chat_accumulator split;

        for (std::size_t offset = 0; offset < stream.size(); offset += 3) {
            split.feed(std::string_view(stream).substr(offset, 3));
        }

        REQUIRE(split.done());
        REQUIRE(split.result().content == "Hello world");
    }

    SECTION("the chat request body keeps the OpenAI wire shape") {
        chat_options options;
        options.provider = "deepseek";
        options.model = "deepseek-chat";
        const json body = json::parse(chat_request_body(options, {}, {}));
        REQUIRE(body.at("model") == "deepseek-chat");
        REQUIRE(body.at("stream_options").at("include_usage") == true);
        chat_tool tool;
        tool.name = "roll_dice";
        tool.parameters_json = "not-json";
        const json tooled = json::parse(chat_request_body(options, {}, {tool}));

        REQUIRE(tooled.at("tools").at(0).at("function").at("name") ==
                "roll_dice");

        REQUIRE(
            tooled.at("tools").at(0).at("function").at("parameters").empty());

        chat_tool_call call;
        call.id = "call_1";
        call.name = "roll_dice";
        call.arguments = "{\"sides\":12}";
        chat_message turn;
        turn.role = "assistant";
        turn.tool_calls.push_back(call);
        const json wire = json::parse(chat_request_body(options, {turn}, {}));

        REQUIRE(
            wire.at("messages").at(0).at("content").get<std::string>().empty());

        REQUIRE(wire.at("messages")
                    .at(0)
                    .at("tool_calls")
                    .at(0)
                    .at("function")
                    .at("arguments") == "{\"sides\":12}");
    }

    SECTION("the chat client rejects an unknown provider") {
        chat_client client;
        chat_options options;
        options.provider = "not-a-provider";
        options.model = "deepseek-chat";
        options.api_key = "key";

        REQUIRE_THROWS_AS(
            client.complete(options, {}, {}, [] { return false; }, {}, {}),
            std::invalid_argument);
    }
}
