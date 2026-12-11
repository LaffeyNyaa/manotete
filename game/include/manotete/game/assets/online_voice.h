#pragma once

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
/** The rate a capture is encoded at and the frame cap it is trimmed to; one
    struct because a rate and a count are both plain numbers that compile in
    either order. */
struct wav_capture {
    int sample_rate;
    std::size_t max_samples;
};

/** The bytes of a RIFF/WAVE file holding `samples` as mono 16-bit PCM, capped
    at the capture's frame limit. */
std::string encode_wav_pcm16(std::span<const float> samples,
                             const wav_capture &capture);

/** Enrolls a DashScope sample at `path` and returns its deployed voice id, or
   empty when unusable/cancelled; throws when the service fails, `error` says
   why. */
std::string clone_online_voice(const engine::online::dashscope_client &client,
                               const voice_online_config &config,
                               const std::string &path,
                               const std::function<bool()> &cancelled,
                               std::string *error = nullptr);

/** Fish requires an existing reference; DashScope enrolls `path` once and
    remembers its clone in `voices`. Empty with `error` naming the reason. */
std::string ensure_online_voice(const engine::online::dashscope_client &client,
                                const voice_online_config &config,
                                const std::string &path,
                                std::map<std::string, std::string> &voices,
                                const std::function<bool()> &cancelled,
                                std::string *error = nullptr,
                                const std::string &reference_id = {});

/** What the provider rule and the character carry for one utterance: which
    service speaks, the sample to speak with, and the Fish reference id. One
    struct because three views in a row are interchangeable to the compiler. */
struct voice_source {
    std::string_view provider;
    std::string_view sample;
    std::string_view reference_id;
};

/** Fish requires an existing reference; local and other online providers
   require a sample and ignore that reference. */
bool voice_source_available(bool online, const voice_source &source);

/** The speech model a request would run on: which provider serves it and
    which model id that provider must list. */
struct voice_model_ref {
    std::string_view provider;
    std::string_view model;
};

/** Whether the configured speech model accepts a tone prompt: every online
    model the settings offer documents either an instruction field or inline
    delivery tags, while the local model has no such channel and always speaks
    its default tone. An unknown or unconfigured model reports false so the UI
    hides the tone control instead of sending a prompt the service rejects. */
bool tts_supports_tone(bool tts_online, const voice_model_ref &model);

/** Translates `text` into `target_language` with the glossary `terms`; false
    when cancelled, failed, or nothing came back. */
bool translate_online(const engine::online::dashscope_client &client,
                      const voice_online_config &config,
                      const std::string &text,
                      const std::string &target_language,
                      const engine::inference::term *terms,
                      std::size_t term_count,
                      const std::function<bool()> &cancelled,
                      std::string &out_text);

/** Synthesizes `text` in the cloned voice `voice_id`, handing every chunk to
    `on_pcm`; false when cancelled, failed, or no audio arrived. `language_hint`
    is the TTS code of a translated target and empty otherwise, because a
    locally sniffed guess must never override the service's own detection; Fish
    has no language field at all. `tone` asks for the expressive delivery on a
    model that supports one; it is ignored for a model that does not. */
bool synthesize_online(const engine::online::dashscope_client &client,
                       const voice_online_config &config,
                       const std::string &text, const std::string &voice_id,
                       const std::string &language_hint, data::tts_tone tone,
                       const std::function<bool()> &cancelled,
                       const std::function<void(std::vector<std::int16_t>,
                                                std::uint32_t)> &on_pcm);
} // namespace manotete::game::assets
