#ifndef MANOTETE_GAME_ASSETS_ONLINE_VOICE_H
#define MANOTETE_GAME_ASSETS_ONLINE_VOICE_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/voice.h"

namespace manotete::game::assets {
/// The rate a capture is encoded at and the frame cap it is trimmed to; one
/// struct because a rate and a count are both plain numbers that compile in
/// either order.
struct wav_capture {
    int sample_rate;
    std::size_t max_samples;
};

/// The bytes of a RIFF/WAVE file holding `samples` as mono 16-bit PCM, capped
/// at the capture's frame limit.
std::string encode_wav_pcm16(std::span<const float> samples,
                             const wav_capture &capture);

/// DashScope and Fish service calls that reach the network or the voice cache.
class online_voice_io {
  public:
    /// Enrolls a DashScope sample at `path` and returns its deployed voice id,
    /// or empty when unusable/cancelled; `error` receives the localized reason.
    /// @param client DashScope client used for enrollment.
    /// @param config Provider credentials and voice settings.
    /// @param path Sample file to enroll.
    /// @param cancelled Cancellation predicate checked while the service runs.
    /// @param error Optional recipient for the localized failure reason.
    /// @return The deployed voice id, or empty on refusal or cancellation.
    /// @throws std::runtime_error or std::bad_alloc when the service or an
    ///         allocation fails.
    static std::string clone_online_voice(
        const engine::online::dashscope_client &client,
        const voice_online_config &config, const std::string &path,
        const std::function<bool()> &cancelled, std::string *error = nullptr);

    /// Fish requires an existing reference; DashScope enrolls `path` once and
    /// remembers its clone in `voices`.
    /// @param client DashScope client used for enrollment.
    /// @param config Provider credentials and voice settings.
    /// @param path Sample file to enroll.
    /// @param voices Cache of already enrolled voice ids, updated in place.
    /// @param cancelled Cancellation predicate checked while the service runs.
    /// @param error Optional recipient for the localized failure reason.
    /// @param reference_id Fish reference id used when the provider is Fish.
    /// @return The voice id, or empty on refusal or cancellation.
    /// @throws std::runtime_error or std::bad_alloc when enrollment or an
    ///         allocation fails.
    static std::string ensure_online_voice(
        const engine::online::dashscope_client &client,
        const voice_online_config &config, const std::string &path,
        std::map<std::string, std::string> &voices,
        const std::function<bool()> &cancelled, std::string *error = nullptr,
        const std::string &reference_id = {});

    /// Translates `text` into `target_language` with the glossary `terms`.
    /// @param client DashScope client used for translation.
    /// @param config Provider credentials and translation settings.
    /// @param text Source text to translate.
    /// @param target_language Language code to translate into.
    /// @param terms Glossary terms, or nullptr when `term_count` is zero.
    /// @param term_count Number of entries in `terms`.
    /// @param cancelled Cancellation predicate checked while the service runs.
    /// @param out_text Recipient for the translated text.
    /// @return True when a non-empty translation arrived.
    /// @throws std::runtime_error or std::bad_alloc when the service or an
    ///         allocation fails.
    static bool translate_online(const engine::online::dashscope_client &client,
                                 const voice_online_config &config,
                                 const std::string &text,
                                 const std::string &target_language,
                                 const engine::inference::term *terms,
                                 std::size_t term_count,
                                 const std::function<bool()> &cancelled,
                                 std::string &out_text);

    /// Synthesizes `text` in the cloned voice `voice_id`, handing every chunk
    /// to `on_pcm`. `language_hint` is the TTS code of a translated target and
    /// empty otherwise, because a locally sniffed guess must never override the
    /// service's own detection; Fish has no language field at all. `tone` asks
    /// for expressive delivery on a model that supports one; it is ignored for
    /// a model that does not.
    /// @param client DashScope client used for synthesis.
    /// @param config Provider credentials and voice settings.
    /// @param text Text to speak.
    /// @param voice_id Deployed voice id to speak with.
    /// @param language_hint Optional TTS language code of a translated target.
    /// @param tone Expressive delivery requested from the model.
    /// @param cancelled Cancellation predicate checked while the service runs.
    /// @param on_pcm Callback receiving each decoded PCM chunk.
    /// @return True when at least one audio chunk arrived.
    /// @throws std::runtime_error or std::bad_alloc when synthesis or an
    ///         allocation fails.
    static bool synthesize_online(
        const engine::online::dashscope_client &client,
        const voice_online_config &config, const std::string &text,
        const std::string &voice_id, const std::string &language_hint,
        data::tts_tone tone, const std::function<bool()> &cancelled,
        const std::function<void(std::vector<std::int16_t>, std::uint32_t)>
            &on_pcm);
};

/// What the provider rule and the character carry for one utterance: which
/// service speaks, the sample to speak with, and the Fish reference id. One
/// struct because three views in a row are interchangeable to the compiler.
struct voice_source {
    std::string_view provider;
    std::string_view sample;
    std::string_view reference_id;
};

/// Fish needs an existing reference id; every other provider needs an
/// imported sample.
bool voice_source_available(const voice_source &source);

/// The speech model a request would run on: which provider serves it and
/// which model id that provider must list.
struct voice_model_ref {
    std::string_view provider;
    std::string_view model;
};

/// Whether the configured speech model accepts a tone prompt: every online
/// model the settings offer documents either an instruction field or inline
/// delivery tags. An unknown or unconfigured model reports false so the UI
/// hides the tone control instead of sending a prompt the service rejects.
bool tts_supports_tone(const voice_model_ref &model);
} // namespace manotete::game::assets

#endif // MANOTETE_GAME_ASSETS_ONLINE_VOICE_H
