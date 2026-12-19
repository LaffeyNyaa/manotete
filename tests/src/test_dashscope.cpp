#include <algorithm>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/http.h"

namespace {
using manotete::engine::online::dashscope_speech;
using manotete::engine::online::dashscope_tts_language_hints;
using manotete::engine::online::dashscope_tts_request;
using manotete::engine::online::http_request;

bool has_header(const http_request &request, std::string_view name,
                std::string_view value) {
    return std::ranges::find(request.headers,
                             std::pair<std::string, std::string>{
                                 std::string(name), std::string(value)}) !=
           request.headers.end();
}

nlohmann::json request_input(const std::string &language_hint,
                             const std::string &instruction = {}) {
    const dashscope_speech speech{
        .api_key = "test-key",
        .model = "cosyvoice-v3.5-plus",
        .text = "Hello",
        .voice = "voice-id",
        .language_hint = language_hint,
        .instruction = instruction,
    };

    const std::string body = dashscope_tts_request(speech).body;

    return nlohmann::json::parse(body).at("input");
}
} // namespace

TEST_CASE("the DashScope speech request keeps the native SSE PCM contract",
          "[dashscope]") {
    SECTION("request shape") {
        const http_request request = dashscope_tts_request({
            .api_key = "test-key",
            .model = "cosyvoice-v3.5-plus",
            .text = "Hello",
            .voice = "voice-id",
            .language_hint = "en",
            .instruction = {},
        });

        REQUIRE(request.url ==
                "https://maas.qianwenaiapi.com/api/v1/services/audio/tts/"
                "SpeechSynthesizer");

        REQUIRE(has_header(request, "Authorization", "Bearer test-key"));
        REQUIRE(has_header(request, "X-DashScope-SSE", "enable"));

        const nlohmann::json body = nlohmann::json::parse(request.body);

        REQUIRE(body.at("model") == "cosyvoice-v3.5-plus");
        REQUIRE(body.at("input").at("voice") == "voice-id");
        REQUIRE(body.at("input").at("format") == "pcm");
        REQUIRE(body.at("input").at("sample_rate") == 48000);
    }

    SECTION("a language hint only for a supported translated target") {
        for (const std::string_view code : dashscope_tts_language_hints) {
            const nlohmann::json input = request_input(std::string(code));

            REQUIRE(input.at("language_hints").size() == 1);

            REQUIRE(input.at("language_hints").at(0).get<std::string>() ==
                    code);
        }

        for (const std::string &hint : {"", "xx", "en-US", "Chinese", "ZH"}) {
            REQUIRE_FALSE(request_input(hint).contains("language_hints"));
        }
    }

    SECTION("a tone prompt only when one is asked for") {
        REQUIRE(request_input("en", "speak happily").at("instruction") ==
                "speak happily");

        REQUIRE_FALSE(request_input("en", "").contains("instruction"));
    }
}
