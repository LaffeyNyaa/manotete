#include "mano/game/assets/online_voice.h"

#include <chrono>
#include <cstdint>
#include <exception>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "mano/engine/core/sha256.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"
#include "mano/engine/media/wav.h"
#include "mano/engine/online/fishaudio.h"
#include "mano/engine/online/tokenhub.h"

#include "mano/game/assets/fish_speech.h"

namespace mano::game::assets {

namespace {

constexpr std::size_t clone_prefix_length = 10;
constexpr float clone_min_seconds = 10.0f;
constexpr std::size_t clone_max_seconds = 20;
constexpr std::chrono::seconds clone_poll_interval(1);
constexpr std::chrono::seconds clone_deploy_limit(15);

/** Fills `error` with a localized reason, so a failure the loading screen shows
    reads as a whole sentence there and the log can name the file itself. */
void set_error(std::string *error, std::string_view reason) {
    if (error == nullptr) {
        return;
    }

    *error = engine::i18n::tr(reason);
}

} // namespace

std::string encode_wav_pcm16(const float *samples, std::size_t count,
                             int sample_rate, std::size_t max_samples) {
    if (samples == nullptr) {
        count = 0;
    }

    if (count > max_samples) {
        count = max_samples;
    }

    const std::vector<std::uint8_t> wave = engine::media::wav_encode_mono16(
        std::span<const float>(samples, count), sample_rate);

    return std::string(reinterpret_cast<const char *>(wave.data()),
                       wave.size());
}

std::string clone_online_voice(const engine::online::dashscope_client &client,
                               const voice_online_config &config,
                               const std::string &path,
                               const std::function<bool()> &cancelled,
                               std::string *error) {
    if (error != nullptr) {
        error->clear();
    }

    if (path.empty() || cancelled()) {
        return {};
    }

    // Enrollment runs at the sample's native rate: DashScope builds the clone
    // at the enrollment rate, so a forced 16 kHz would cap output at ~8 kHz.
    const engine::media::clip sample = engine::media::decode(path);

    const float seconds = static_cast<float>(sample.samples.size()) /
                          static_cast<float>(sample.sample_rate);

    if (seconds < clone_min_seconds) {
        set_error(error, engine::i18n::key::voiceCloneShortSample);
        return {};
    }

    // The enrollment rate is part of the fingerprint so a clone made in an
    // older format is never reused.
    const std::string digest =
        engine::core::sha256_hex(engine::core::sha256_file(path));

    const std::string fingerprint =
        digest + ":" + std::to_string(sample.sample_rate);

    const std::string prefix =
        engine::core::sha256_hex(
            engine::core::sha256(fingerprint.data(), fingerprint.size()))
            .substr(0, clone_prefix_length);

    if (config.tts_provider == engine::online::fishaudio_provider_id) {
        const std::string wav = encode_wav_pcm16(
            sample.samples.data(), sample.samples.size(), sample.sample_rate,
            clone_max_seconds * static_cast<std::size_t>(sample.sample_rate));

        const engine::online::fishaudio_client fish;

        return fish.ensure_voice(config.tts_key,
                                 engine::core::sha256_hex(engine::core::sha256(
                                     fingerprint.data(), fingerprint.size())),
                                 wav, cancelled);
    }

    if (!config.tts_provider.empty() &&
        config.tts_provider != engine::online::dashscope_provider_id) {
        set_error(error, engine::i18n::key::voiceProviderUnsupported);
        return {};
    }

    std::string voice_id;
    bool deployed = false;

    for (const engine::online::dashscope_voice_entry &entry :
         client.voice_list(config.tts_key, prefix)) {
        if (entry.target_model == config.tts_model) {
            voice_id = entry.voice_id;
            deployed = entry.status == "OK";
            break;
        }
    }

    if (voice_id.empty()) {
        const std::size_t clone_max_samples =
            clone_max_seconds * static_cast<std::size_t>(sample.sample_rate);

        const std::string wav =
            encode_wav_pcm16(sample.samples.data(), sample.samples.size(),
                             sample.sample_rate, clone_max_samples);

        voice_id =
            client.voice_create(config.tts_key, config.tts_model, prefix, wav);
    }

    if (deployed || cancelled()) {
        return voice_id;
    }

    const std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + clone_deploy_limit;

    while (std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(clone_poll_interval);

        if (cancelled()) {
            return {};
        }

        for (const engine::online::dashscope_voice_entry &entry :
             client.voice_list(config.tts_key, prefix)) {
            if (entry.voice_id == voice_id) {
                deployed = entry.status == "OK";
                break;
            }
        }

        if (deployed) {
            return voice_id;
        }
    }

    set_error(error, engine::i18n::key::voiceCloneDeployTimeout);

    return {};
}

std::string ensure_online_voice(const engine::online::dashscope_client &client,
                                const voice_online_config &config,
                                const std::string &path,
                                std::map<std::string, std::string> &voices,
                                const std::function<bool()> &cancelled,
                                std::string *error,
                                const std::string &reference_id) {
    if (error != nullptr) {
        error->clear();
    }

    if (cancelled()) {
        return {};
    }

    if (config.tts_provider == engine::online::fishaudio_provider_id &&
        !reference_id.empty()) {
        return reference_id;
    }

    const std::string key_material = config.tts_provider + "\n" +
                                     config.tts_model + "\n" + config.tts_key +
                                     "\n" + path;

    const std::string cache_key = engine::core::sha256_hex(
        engine::core::sha256(key_material.data(), key_material.size()));

    const auto found = voices.find(cache_key);

    if (found != voices.end()) {
        return found->second;
    }

    if (path.empty() || cancelled()) {
        return {};
    }

    std::string voice_id;

    try {
        voice_id = clone_online_voice(client, config, path, cancelled, error);
    } catch (const std::exception &failure) {
        if (error != nullptr) {
            *error = failure.what();
        }
    } catch (...) {
        if (error != nullptr) {
            *error =
                engine::i18n::tr(engine::i18n::key::logUnexpectedErrorUnknown);
        }
    }

    if (!cancelled()) {
        voices[cache_key] = voice_id;
    }

    return voice_id;
}

bool voice_source_available(bool online, std::string_view provider,
                            std::string_view sample,
                            std::string_view reference_id) {
    return !sample.empty() ||
           (online && provider == engine::online::fishaudio_provider_id &&
            !reference_id.empty());
}

bool translate_online(const engine::online::dashscope_client &client,
                      const voice_online_config &config,
                      const std::string &text,
                      const std::string &target_language,
                      const engine::inference::term *terms,
                      std::size_t term_count,
                      const std::function<bool()> &cancelled,
                      std::string &out_text) {
    if (config.mt_provider == engine::online::tokenhub_provider_id) {
        const engine::online::tokenhub_client tokenhub;

        return tokenhub.translate(config.mt_key, config.mt_model, text,
                                  target_language, terms, term_count, cancelled,
                                  out_text) &&
               !out_text.empty();
    }

    return client.translate(config.mt_key, config.mt_model, text,
                            target_language, terms, term_count, cancelled,
                            out_text) &&
           !out_text.empty();
}

bool synthesize_online(const engine::online::dashscope_client &client,
                       const voice_online_config &config,
                       const std::string &text, const std::string &voice_id,
                       const std::function<bool()> &cancelled,
                       const std::function<void(std::vector<std::int16_t>,
                                                std::uint32_t)> &on_pcm) {
    bool delivered = false;

    const auto on_chunk = [&on_pcm, &cancelled,
                           &delivered](const std::int16_t *samples,
                                       std::size_t count, std::uint32_t rate) {
        if (cancelled() || samples == nullptr || count == 0 || rate == 0) {
            return;
        }

        delivered = true;
        on_pcm(std::vector<std::int16_t>(samples, samples + count), rate);
    };

    if (config.tts_provider == engine::online::fishaudio_provider_id) {
        const fish_speech_plan plan =
            plan_fish_speech(config.tts_provider, config.tts_model, text, voice_id);
        const engine::online::fishaudio_client fish;

        fish.tts_stream(config.tts_key, plan.model, plan.text, voice_id,
                        cancelled, on_chunk);
    } else if (config.tts_provider.empty() ||
               config.tts_provider == engine::online::dashscope_provider_id) {
        client.tts_stream(config.tts_key, config.tts_model, text, voice_id,
                          cancelled, on_chunk);
    }

    return delivered;
}

} // namespace mano::game::assets
