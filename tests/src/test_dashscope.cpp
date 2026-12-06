#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "mano/engine/online/dashscope.h"
#include "mano/engine/online/http.h"

namespace {

using mano::engine::online::dashscope_tts_language_hints;
using mano::engine::online::dashscope_tts_request;
using mano::engine::online::http_request;

bool has_header(const http_request &request, std::string_view name,
                std::string_view value) {
    return std::find(request.headers.begin(), request.headers.end(),

                     std::pair<std::string, std::string>{std::string(name),
                                                         std::string(value)}) !=

           request.headers.end();
}

nlohmann::json request_input(const std::string &language_hint,
                             const std::string &instruction = {}) {
    const std::string body =
        dashscope_tts_request("test-key", "cosyvoice-v3.5-plus", "Hello",
                              "voice-id", language_hint, instruction)
            .body;

    return nlohmann::json::parse(body)["input"];
}

} // namespace

TEST_CASE("the DashScope speech request keeps the native SSE PCM contract",
          "[dashscope]") {
    const http_request request = dashscope_tts_request(
        "test-key", "cosyvoice-v3.5-plus", "Hello", "voice-id", "en", {});

    REQUIRE(request.url ==
            "https://maas.qianwenaiapi.com/api/v1/services/audio/tts/"
            "SpeechSynthesizer");

    REQUIRE(has_header(request, "Authorization", "Bearer test-key"));
    REQUIRE(has_header(request, "Content-Type", "application/json"));
    REQUIRE(has_header(request, "X-DashScope-SSE", "enable"));

    const nlohmann::json body = nlohmann::json::parse(request.body);

    REQUIRE(body["model"] == "cosyvoice-v3.5-plus");
    REQUIRE(body["input"]["text"] == "Hello");
    REQUIRE(body["input"]["voice"] == "voice-id");
    REQUIRE(body["input"]["format"] == "pcm");
    REQUIRE(body["input"]["sample_rate"] == 48000);
    REQUIRE(body["input"]["volume"] == 100);
}

TEST_CASE("DashScope hints a language only for a supported translated target",
          "[dashscope]") {
    for (const std::string_view code : dashscope_tts_language_hints) {
        const nlohmann::json input = request_input(std::string(code));

        REQUIRE(input.contains("language_hints"));
        REQUIRE(input["language_hints"].is_array());
        REQUIRE(input["language_hints"].size() == 1);

        REQUIRE(input["language_hints"][0].get<std::string>() == code);
    }

    /** Empty means the utterance was not translated, so the service has to
        detect the spoken language itself; the translation target's display name
        must never become a hint. */
    for (const std::string &hint :
         {"", "xx", "en-US", "Chinese", "English", "ZH"}) {
        const nlohmann::json input = request_input(hint);

        REQUIRE_FALSE(input.contains("language_hints"));
    }
}

TEST_CASE("DashScope carries a tone prompt only when one is asked for",
          "[dashscope]") {
    const nlohmann::json toned = request_input("en", "speak happily");

    REQUIRE(toned["instruction"] == "speak happily");

    /** The default delivery sends no field at all, so the service keeps the
        voice as the speaker recorded it. */
    const nlohmann::json plain = request_input("en", "");

    REQUIRE_FALSE(plain.contains("instruction"));
}
