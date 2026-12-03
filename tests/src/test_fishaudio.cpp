#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "mano/engine/online/fishaudio.h"
#include "mano/engine/online/pcm.h"

#include "mano/game/assets/fish_speech.h"
#include "mano/game/assets/fish_voices.h"
#include "mano/game/assets/online_voice.h"
#include "mano/game/ui/online_config_fields.h"

TEST_CASE("Fish sends the model as a header and the voice as a reference",
          "[fishaudio]") {
    namespace online = mano::engine::online;
    const std::string voice = "9f5d17456791478bb8da6d5976f2f932";

    for (const std::string_view model : online::fishaudio_tts_model_ids) {
        const online::http_request request = online::fishaudio_tts_request(
            "test-key", std::string(model), "Hello", voice);

        const nlohmann::json body = nlohmann::json::parse(request.body);
        REQUIRE(request.url == "https://api.fish.audio/v1/tts");
        REQUIRE(request.method == "POST");

        REQUIRE(std::find(request.headers.begin(), request.headers.end(),
                          std::pair<std::string, std::string>{
                              "model", model}) != request.headers.end());

        REQUIRE(body["reference_id"] == voice);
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

    for (const assets::fish_voice_preset &preset : assets::fish_voice_presets) {
        REQUIRE(assets::ensure_online_voice(
                    client, config, "missing-sample.wav", voices,
                    [] { return false; }, &error,

                    std::string(preset.reference_id)) == preset.reference_id);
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

TEST_CASE("the embedded Fish presets are byte-for-byte the authored document",
          "[fishaudio]") {
    std::ifstream source(MANO_VOICE_PRESETS_SOURCE, std::ios::binary);
    REQUIRE(source.good());

    const std::string original{std::istreambuf_iterator<char>(source),
                               std::istreambuf_iterator<char>()};

    REQUIRE(mano::game::assets::fish_voice_source() == original);
    const auto document = nlohmann::ordered_json::parse(original);
    REQUIRE(document.size() == mano::game::assets::fish_voice_presets.size());

    for (const auto &preset : mano::game::assets::fish_voice_presets) {
        const auto found = std::find_if(
            document.begin(), document.end(), [&preset](const auto &entry) {
                return entry["id"].template get<std::string>() ==
                       preset.reference_id;
            });

        REQUIRE(found != document.end());
    }
}

TEST_CASE("every Fish voice sends the original preset values without rewriting",
          "[fishaudio]") {
    namespace assets = mano::game::assets;

    const auto document =
        nlohmann::ordered_json::parse(assets::fish_voice_source());

    const std::string spoken = "The original dialogue remains unchanged.";

    for (const auto &entry : document) {
        const std::string id = entry["id"].get<std::string>();

        const auto plan =
            assets::plan_fish_speech("fish-audio", "s3-pro", spoken, id);

        REQUIRE(plan.model == entry["engine"].get<std::string>());
        REQUIRE(plan.text.ends_with(spoken));

        for (auto field = entry.begin(); field != entry.end(); ++field) {
            if (field.key() == "style" || field.key() == "speech" ||
                field.key() == "first_person" || field.key() == "laugh") {
                const std::string value = field.value().get<std::string>();

                if (!value.empty()) {
                    REQUIRE(plan.text.find(value) != std::string::npos);
                }
            } else if (field.key() == "address") {
                for (auto address = field.value().begin();
                     address != field.value().end(); ++address) {
                    const std::string original =
                        address.value().get<std::string>();

                    REQUIRE(plan.text.find("address." + address.key() + ": " +
                                           original) != std::string::npos);
                }
            }
        }

        const auto request = mano::engine::online::fishaudio_tts_request(
            "test-key", plan.model, plan.text, id);

        const auto body = nlohmann::json::parse(request.body);
        REQUIRE(body["text"] == plan.text);
        REQUIRE(body["reference_id"] == id);

        REQUIRE(std::find(request.headers.begin(), request.headers.end(),
                          std::pair<std::string, std::string>{
                              "model", entry["engine"].get<std::string>()}) !=

                request.headers.end());
    }

    const auto honoka = assets::plan_fish_speech(
        "fish-audio", "s3-pro", spoken, "8645bf43c5f540bcb870b4b7bc0d7dff");

    REQUIRE(honoka.model == "s2.1-pro-free");

    REQUIRE(honoka.text.find(document["honoka"]["style"].get<std::string>()) !=
            std::string::npos);
}

TEST_CASE("Fish presets do not alter other backends or unlisted voices",
          "[fishaudio]") {
    using mano::game::assets::plan_fish_speech;
    const std::string text = "Unchanged dialogue";
    const std::string id = "9f5d17456791478bb8da6d5976f2f932";

    for (const std::string_view provider :
         {"", "local", "dashscope-cn-beijing", "tokenhub-cn-guangzhou"}) {
        const auto plan =
            plan_fish_speech(provider, "original-model", text, id);

        REQUIRE(plan.model == "original-model");
        REQUIRE(plan.text == text);
    }

    const auto custom =
        plan_fish_speech("fish-audio", "s3-pro", text, "unlisted");

    REQUIRE(custom.model == "s3-pro");
    REQUIRE(custom.text == text);
    const auto empty = plan_fish_speech("fish-audio", "s3-pro", "", id);
    REQUIRE(empty.model == "s3-pro");
    REQUIRE(empty.text.empty());
}
