#include "mano/game/assets/online_voice.h"

#include <chrono>
#include <cstdint>
#include <cstring>
#include <exception>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "mano/engine/core/sha256.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"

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
    if (count > max_samples) {
        count = max_samples;
    }

    std::string bytes;
    bytes.resize(44 + count * 2);

    const auto write_u16 = [&bytes](std::size_t offset, std::uint16_t value) {
        bytes[offset] = static_cast<char>(value & 0xffu);
        bytes[offset + 1] = static_cast<char>((value >> 8) & 0xffu);
    };

    const auto write_u32 = [&bytes](std::size_t offset, std::uint32_t value) {
        bytes[offset] = static_cast<char>(value & 0xffu);
        bytes[offset + 1] = static_cast<char>((value >> 8) & 0xffu);
        bytes[offset + 2] = static_cast<char>((value >> 16) & 0xffu);
        bytes[offset + 3] = static_cast<char>((value >> 24) & 0xffu);
    };

    std::memcpy(bytes.data(), "RIFF", 4);
    write_u32(4, static_cast<std::uint32_t>(36 + count * 2));
    std::memcpy(bytes.data() + 8, "WAVE", 4);
    std::memcpy(bytes.data() + 12, "fmt ", 4);
    write_u32(16, 16);
    write_u16(20, 1);
    write_u16(22, 1);
    write_u32(24, static_cast<std::uint32_t>(sample_rate));
    write_u32(28, static_cast<std::uint32_t>(sample_rate) * 2u);
    write_u16(32, 2);
    write_u16(34, 16);
    std::memcpy(bytes.data() + 36, "data", 4);
    write_u32(40, static_cast<std::uint32_t>(count * 2));

    for (std::size_t index = 0; index < count; ++index) {
        float value = samples != nullptr ? samples[index] : 0.0f;

        if (value > 1.0f) {
            value = 1.0f;
        } else if (value < -1.0f) {
            value = -1.0f;
        }

        const auto pcm = static_cast<std::int16_t>(value * 32767.0f);
        write_u16(44 + index * 2, static_cast<std::uint16_t>(pcm));
    }

    return bytes;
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

    // Enrollment runs at the sample's native rate. DashScope builds the clone
    // at the enrollment rate, so a forced 16 kHz enrollment would cap the
    // cloned voice's output bandwidth at ~8 kHz and make online speech sound
    // duller than the local model.
    const engine::media::clip sample = engine::media::decode(path);

    const float seconds = static_cast<float>(sample.samples.size()) /
                          static_cast<float>(sample.sample_rate);

    if (seconds < clone_min_seconds) {
        set_error(error, engine::i18n::key::voiceCloneShortSample);
        return {};
    }

    // The enrollment rate takes part in the fingerprint so a clone made in an
    // older format is never reused; such voices remain listable and deletable
    // through the cloned-voices window, which always queries without a prefix.
    const std::string digest =
        engine::core::sha256_hex(engine::core::sha256_file(path));

    const std::string fingerprint =
        digest + ":" + std::to_string(sample.sample_rate);

    const std::string prefix =
        engine::core::sha256_hex(
            engine::core::sha256(fingerprint.data(), fingerprint.size()))
            .substr(0, clone_prefix_length);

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
                                std::string *error) {
    if (error != nullptr) {
        error->clear();
    }

    const auto found = voices.find(path);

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
        voices[path] = voice_id;
    }

    return voice_id;
}

bool translate_online(const engine::online::dashscope_client &client,
                      const voice_online_config &config,
                      const std::string &text,
                      const std::string &target_language,
                      const engine::inference::term *terms,
                      std::size_t term_count,
                      const std::function<bool()> &cancelled,
                      std::string &out_text) {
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
    return client.tts_stream(
        config.tts_key, config.tts_model, text, voice_id, cancelled,
        [&on_pcm, &cancelled](const std::int16_t *samples, std::size_t count,
                              std::uint32_t rate) {
            if (cancelled() || samples == nullptr || count == 0 || rate == 0) {
                return;
            }

            on_pcm(std::vector<std::int16_t>(samples, samples + count), rate);
        });
}

} // namespace mano::game::assets
