#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/online/pcm.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/tests/test_http.h"

namespace {
namespace assets = manotete::game::assets;
namespace i18n = manotete::engine::i18n;
namespace on = manotete::engine::online;

using assets::online_voice_io;
using assets::voice_online_config;
using assets::voice_source_available;
using manotete::tests::has_header;
using nlohmann::json;

bool deny() { return false; }
} // namespace

TEST_CASE("Fish requests, PCM framing and the voice gate", "[fishaudio]") {
    SECTION("the model goes in a header and the voice as a reference") {
        const std::string voice = "external-fish-voice-id";
        bool framed = true;

        for (const std::string_view model : on::fishaudio_tts_model_ids) {
            const on::http_request request = on::fishaudio_tts_request(
                "test-key", std::string(model), "Hello", voice);

            const json body = json::parse(request.body);

            REQUIRE(has_header(request, "model", model));

            framed = framed && request.url == "https://api.fish.audio/v1/tts" &&
                     body.at("reference_id") == voice &&
                     body.at("format") == "pcm" &&
                     body.at("sample_rate") == 44100 && !body.contains("model");
        }

        REQUIRE(framed);

        REQUIRE_THROWS(on::fishaudio_tts_request("key", "cosyvoice-v3.5-plus",
                                                 "Hello", voice));

        REQUIRE_THROWS(on::fishaudio_tts_request("", "s3-pro", "Hello", voice));
        REQUIRE(on::fishaudio_audio_response({200, "audio/pcm"}));
        REQUIRE_FALSE(on::fishaudio_audio_response({200, "application/json"}));

        for (const long status : {400L, 500L}) {
            REQUIRE_FALSE(on::fishaudio_audio_response({status, "audio/pcm"}));
        }
    }

    SECTION("PCM preserves every signed sample at every byte split") {
        const std::string bytes("\x00\x00\xff\x7f\x00\x80\xff\xff\x34\x12", 10);
        const std::vector<std::int16_t> expected{0, 32767, -32768, -1, 4660};

        for (std::size_t split = 0; split <= bytes.size(); ++split) {
            on::pcm16_state state;
            auto samples = state.feed(bytes.substr(0, split));
            const auto rest = state.feed(bytes.substr(split));
            samples.insert(samples.end(), rest.begin(), rest.end());
            REQUIRE(samples == expected);
            REQUIRE_FALSE(state.has_pending);
        }

        on::pcm16_state state;
        REQUIRE(state.feed(bytes.substr(0, 9)).size() == 4);
        REQUIRE(state.has_pending);
        REQUIRE(state.feed(bytes.substr(9, 1)).size() == 1);
        REQUIRE_FALSE(state.has_pending);
    }

    SECTION("only Fish may skip the reference sample") {
        constexpr std::string_view beijing = "dashscope-cn-beijing";
        REQUIRE(voice_source_available({"fish-audio", "", "voice-id"}));
        REQUIRE_FALSE(voice_source_available({beijing, "", "id"}));
        REQUIRE_FALSE(voice_source_available({"fish-audio", "", ""}));
        const on::dashscope_client client;
        voice_online_config config;
        config.tts_provider = "fish-audio";
        std::map<std::string, std::string> voices;
        std::string error;

        REQUIRE(online_voice_io::ensure_online_voice(
                    client, config, "missing.wav", voices, deny, &error,
                    "external-id") == "external-id");

        REQUIRE(error.empty());
        REQUIRE(voices.empty());

        config.tts_provider = beijing;

        REQUIRE(online_voice_io::ensure_online_voice(client, config, "", voices,
                                                     deny, &error, "voice-id")
                    .empty());

        config.tts_provider = "fish-audio";
        voices["previous-clone"] = "cached-id";

        REQUIRE(online_voice_io::ensure_online_voice(
                    client, config, "missing.wav", voices, deny, &error)
                    .empty());

        REQUIRE(error == i18n::tr(i18n::key::fishAudioVoiceMissing));
        REQUIRE(voices.size() == 1);
    }
}
