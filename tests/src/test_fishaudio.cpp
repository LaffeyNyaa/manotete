#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/online/fishaudio.h"
#include "mano/engine/online/pcm.h"

#include "mano/game/assets/online_voice.h"
#include "mano/game/ui/online_config_fields.h"

TEST_CASE("Fish sends the model as a header and the voice as a reference",
          "[fishaudio]") {
    namespace online = mano::engine::online;
    const std::string voice = "external-fish-voice-id";

    for (const std::string_view model : online::fishaudio_tts_model_ids) {
        const online::http_request request = online::fishaudio_tts_request(
            "test-key", std::string(model), "Hello", voice);

        const nlohmann::json body = nlohmann::json::parse(request.body);
        REQUIRE(request.url == "https://api.fish.audio/v1/tts");

        REQUIRE(std::find(request.headers.begin(), request.headers.end(),
                          std::pair<std::string, std::string>{
                              "model", model}) != request.headers.end());

        REQUIRE(body["reference_id"] == voice);
        REQUIRE(body["text"] == "Hello");
        REQUIRE(body["format"] == "pcm");
        REQUIRE(body["sample_rate"] == 44100);
        REQUIRE_FALSE(body.contains("model"));
        REQUIRE_FALSE(body.contains("input"));
    }

    REQUIRE_THROWS(online::fishaudio_tts_request("key", "cosyvoice-v3.5-plus",
                                                 "Hello", voice));

    REQUIRE_THROWS(
        online::fishaudio_tts_request("key", "unknown", "Hello", voice));

    REQUIRE_THROWS(online::fishaudio_tts_request("", "s3-pro", "Hello", voice));
    REQUIRE_THROWS(online::fishaudio_tts_request("key", "s3-pro", "Hello", ""));
}

TEST_CASE("Fish error and non-PCM responses never become audio",
          "[fishaudio]") {
    using mano::engine::online::fishaudio_audio_response;
    REQUIRE(fishaudio_audio_response({200, "audio/pcm"}));
    REQUIRE(fishaudio_audio_response({200, "application/octet-stream"}));
    REQUIRE(fishaudio_audio_response({200, "Audio/PCM; charset=binary"}));

    for (const long status : {100L, 301L, 400L, 401L, 402L, 429L, 500L}) {
        REQUIRE_FALSE(fishaudio_audio_response({status, "audio/pcm"}));
    }

    REQUIRE_FALSE(fishaudio_audio_response({200, "application/json"}));
    REQUIRE_FALSE(fishaudio_audio_response({200, "text/html"}));
    REQUIRE_FALSE(fishaudio_audio_response({200, "audio/wav"}));
    REQUIRE_FALSE(fishaudio_audio_response({200, "audio/mpeg"}));
    REQUIRE_FALSE(fishaudio_audio_response({200, ""}));
}

TEST_CASE("PCM preserves every signed sample at every byte split",
          "[fishaudio]") {
    using mano::engine::online::pcm16_feed;
    using mano::engine::online::pcm16_state;
    const std::string bytes("\x00\x00\xff\x7f\x00\x80\xff\xff\x34\x12", 10);
    const std::vector<std::int16_t> expected{0, 32767, -32768, -1, 4660};

    for (std::size_t split = 0; split <= bytes.size(); ++split) {
        pcm16_state state;

        std::vector<std::int16_t> samples =
            pcm16_feed(state, bytes.substr(0, split));

        REQUIRE(pcm16_feed(state, "").empty());
        const auto rest = pcm16_feed(state, bytes.substr(split));
        samples.insert(samples.end(), rest.begin(), rest.end());
        REQUIRE(samples == expected);
        REQUIRE_FALSE(state.has_pending);
    }

    pcm16_state state;
    std::vector<std::int16_t> samples;

    for (std::size_t index = 0; index < bytes.size(); ++index) {
        const auto chunk = pcm16_feed(state, bytes.substr(index, 1));
        samples.insert(samples.end(), chunk.begin(), chunk.end());
    }

    REQUIRE(samples == expected);
    REQUIRE(pcm16_feed(state, "\x01").empty());
    REQUIRE(state.has_pending);
}

TEST_CASE("only Fish online synthesis can use a reference without a sample",
          "[fishaudio]") {
    using mano::game::assets::voice_source_available;
    REQUIRE(voice_source_available(true, "fish-audio", "", "voice-id"));
    REQUIRE_FALSE(voice_source_available(false, "fish-audio", "", "voice-id"));

    REQUIRE_FALSE(
        voice_source_available(true, "dashscope-cn-beijing", "", "voice-id"));

    REQUIRE_FALSE(voice_source_available(true, "fish-audio", "", ""));
    REQUIRE_FALSE(voice_source_available(true, "fish-audio", "sample.wav", ""));

    REQUIRE(
        voice_source_available(true, "fish-audio", "sample.wav", "voice-id"));

    REQUIRE(
        voice_source_available(true, "dashscope-cn-beijing", "sample.wav", ""));

    REQUIRE(voice_source_available(false, "fish-audio", "sample.wav", ""));
}

TEST_CASE("Fish references bypass enrollment and never read the sample",
          "[fishaudio]") {
    namespace assets = mano::game::assets;
    const mano::engine::online::dashscope_client client;
    assets::voice_online_config config;
    config.tts_provider = "fish-audio";
    std::map<std::string, std::string> voices;
    std::string error;

    for (const std::string &sample : {"", "missing-sample.wav"}) {
        REQUIRE(assets::ensure_online_voice(
                    client, config, sample, voices, [] { return false; },

                    &error, "external-fish-voice-id") ==

                "external-fish-voice-id");

        REQUIRE(error.empty());
    }

    REQUIRE(voices.empty());

    REQUIRE(
        assets::ensure_online_voice(
            client, config, "", voices, [] { return true; }, &error, "voice-id")

            .empty());
    config.tts_provider = "dashscope-cn-beijing";

    REQUIRE(assets::ensure_online_voice(
                client, config, "", voices, [] { return false; }, &error,

                "voice-id")
                .empty());
}

TEST_CASE("speech model menus follow the provider and preserve old defaults",
          "[fishaudio]") {
    namespace fields = mano::game::ui::online_config_fields;

    const int fish =
        fields::provider_index_of(fields::stage::Tts, "fish-audio");

    REQUIRE(fields::provider_id_at(fields::stage::Tts, fish) == "fish-audio");
    REQUIRE(fields::model_id_at(fields::stage::Tts, fish, 0) == "s3-pro");

    REQUIRE(fields::model_id_at(fields::stage::Tts, 0, 0) ==
            "cosyvoice-v3.5-plus");

    REQUIRE(fields::tts_model_ids(fish).size() ==
            mano::engine::online::fishaudio_tts_model_ids.size());

    for (const std::string &model : fields::tts_model_ids(fish)) {
        const int index =
            fields::model_index_of(fields::stage::Tts, fish, model);

        REQUIRE(fields::model_id_at(fields::stage::Tts, fish, index) == model);
    }

    REQUIRE(fields::model_index_of(fields::stage::Tts, fish,
                                   "cosyvoice-v3.5-plus") == 0);
}

TEST_CASE("Fish without a voice ID never enrolls or reuses a sample clone",
          "[fishaudio]") {
    namespace assets = mano::game::assets;
    const mano::engine::online::dashscope_client client;
    assets::voice_online_config config;
    config.tts_provider = "fish-audio";
    std::map<std::string, std::string> voices{{"previous-clone", "cached-id"}};
    const auto before = voices;
    std::string error;

    for (const std::string &sample : {"", "missing-sample.wav"}) {
        REQUIRE(
            assets::ensure_online_voice(
                client, config, sample, voices, [] { return false; }, &error)

                .empty());

        REQUIRE(error == mano::engine::i18n::tr(
                             mano::engine::i18n::key::fishAudioVoiceMissing));

        REQUIRE(voices == before);
    }

    REQUIRE(
        assets::clone_online_voice(
            client, config, "missing-sample.wav", [] { return false; }, &error)

            .empty());

    REQUIRE(error == mano::engine::i18n::tr(
                         mano::engine::i18n::key::fishAudioVoiceMissing));
}
