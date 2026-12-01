#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "mano/engine/online/dashscope.h"

#include "mano/game/assets/voice.h"

namespace mano::game::assets {

/** The bytes of a RIFF/WAVE file holding `samples` as mono 16-bit PCM at
    `sample_rate`, capped at `max_samples` frames. */
std::string encode_wav_pcm16(const float *samples, std::size_t count,
                             int sample_rate, std::size_t max_samples);

/** Enrolls the voice sample at `path` with the online voice service and
    returns its voice id once deployed; an empty string when the sample is
    unusable or the wait was cancelled; throws std::runtime_error when the
    service fails. `error` receives why no usable voice came back, in the
    service's own words where it reports one. */
std::string clone_online_voice(const engine::online::dashscope_client &client,
                               const voice_online_config &config,
                               const std::string &path,
                               const std::function<bool()> &cancelled,
                               std::string *error = nullptr);

/** The cloned voice id of the sample at `path`, enrolling it on the first
    request and remembering the outcome in `voices`; an empty string when the
    sample is unusable or enrolment failed, with `error` naming the reason. */
std::string ensure_online_voice(const engine::online::dashscope_client &client,
                                const voice_online_config &config,
                                const std::string &path,
                                std::map<std::string, std::string> &voices,
                                const std::function<bool()> &cancelled,
                                std::string *error = nullptr);

/** Translates `text` into `target_language` with the translation model of
    `config`, honoring the glossary terms; returns false when cancelled, on
    failure or when nothing was translated. */
bool translate_online(const engine::online::dashscope_client &client,
                      const voice_online_config &config,
                      const std::string &text,
                      const std::string &target_language,
                      const engine::inference::term *terms,
                      std::size_t term_count,
                      const std::function<bool()> &cancelled,
                      std::string &out_text);

/** Streams the synthesis of `text` in the cloned voice `voice_id` with the
    speech model of `config` and hands every decoded chunk to `on_pcm`;
    returns false when cancelled, on failure or when no audio arrived. */
bool synthesize_online(const engine::online::dashscope_client &client,
                       const voice_online_config &config,
                       const std::string &text, const std::string &voice_id,
                       const std::function<bool()> &cancelled,
                       const std::function<void(std::vector<std::int16_t>,
                                                std::uint32_t)> &on_pcm);

} // namespace mano::game::assets
