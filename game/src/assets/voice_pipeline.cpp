#include "voice_pipeline.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"
#include "mano/engine/media/audio_normalize.h"

#include "mano/game/assets/online_voice.h"

namespace mano::game::assets {

namespace {

std::vector<std::int16_t> to_pcm16(const float *samples, std::size_t count) {
    std::vector<std::int16_t> pcm(count);

    for (std::size_t index = 0; index < count; ++index) {
        float value = samples[index];

        if (value > 1.0f) {
            value = 1.0f;
        } else if (value < -1.0f) {
            value = -1.0f;
        }

        pcm[index] = static_cast<std::int16_t>(value * 32767.0f);
    }

    return pcm;
}

// Loudness normalization for outgoing voice. Every synthesis path (local TTS,
// online DashScope, any model, any audio sample) converges at push_chunk, so
// normalizing here makes the perceived loudness consistent regardless of
// source as long as the listener's Voice volume setting is unchanged.
//
// A streaming automatic gain control targets the shared voice_target_rms:
// quiet speech is lifted, already-loud speech is pulled down, so all sources
// end up equally loud. The gain moves by a duration-based fraction of the way
// toward its target each chunk (fast down, slow up) and the samples are soft
// limited; the gain and limiter math lives in engine::media so voice files
// saved by the script editor reach the same loudness as live playback.
//
// The dynamics must be driven by chunk duration, not by a fixed per-chunk
// step. Online synthesis streams many ~80 ms chunks while local synthesis
// emits ~0.67 s ones; a fixed fraction per chunk made the online gain adapt
// eight times faster in real time, and phrase-tail gaps between chunks (RMS
// just above the gate) cranked it far past the level real speech needs, so
// the next phrase onset was blared and peak-limited into pumping distortion.
// Chunks below the hold threshold shortly after a loud one are therefore
// frozen out, and raising the gain uses a longer time constant than lowering
// it, so neither breath tails nor long silences can pump the level up.
constexpr float voice_smooth = 0.3f;      // most gain changes per chunk
constexpr float voice_smooth_fall = 0.6f; // gain decrease time constant (s)
constexpr float voice_smooth_rise = 2.0f; // gain increase time constant (s)
constexpr float voice_hold_rms = 0.10f;   // a chunk this loud is speech
constexpr float voice_hold_time = 0.5f;   // no gain rise this long after speech

/** Normalizes `pcm` in place. Stateful across calls so loudness stays
    consistent within and across utterances; `sample_rate` converts the chunk
    length to seconds. Empty input is a no-op. */
void apply_voice_normalizer(voice_detail::voice_normalizer &normalizer,
                            std::vector<std::int16_t> &pcm,
                            std::uint32_t sample_rate) {
    if (pcm.empty()) {
        return;
    }

    const float rms = voice_tail_rms_of(pcm);

    const float seconds = sample_rate > 0 ? static_cast<float>(pcm.size()) /
                                                static_cast<float>(sample_rate)
                                          : 0.0f;

    normalizer.hold = std::max(0.0f, normalizer.hold - seconds);

    if (rms > engine::media::voice_gate_rms &&
        !(normalizer.hold > 0.0f && rms < voice_hold_rms)) {
        const float desired = engine::media::voice_loudness_gain(rms);

        const float time_constant =
            desired > normalizer.gain ? voice_smooth_rise : voice_smooth_fall;

        const float weight = std::min(voice_smooth, seconds / time_constant);

        normalizer.gain += (desired - normalizer.gain) * weight;
    }

    if (rms >= voice_hold_rms) {
        normalizer.hold = voice_hold_time;
    }

    engine::media::apply_loudness_gain(pcm.data(), pcm.size(), normalizer.gain);
}

} // namespace

float voice_tail_rms_of(const std::vector<std::int16_t> &samples) {
    return engine::media::pcm16_rms(samples.data(), samples.size());
}

void voice_tail_process(voice_tail &tail, voice_chunk chunk,
                        std::vector<voice_chunk> &deliver) {
    if (chunk.utterance != tail.utterance) {
        tail.held.clear();
        tail.utterance = chunk.utterance;
        tail.seen_first = false;
    }

    if (!chunk.last && !chunk.samples.empty()) {
        if (!tail.seen_first) {
            tail.seen_first = true;
        } else if (voice_tail_rms_of(chunk.samples) < voice_tail_gate_rms) {
            tail.held.push_back(std::move(chunk));
            return;
        }
    } else if (chunk.last) {
        tail.held.clear();
    }

    while (!tail.held.empty()) {
        deliver.push_back(std::move(tail.held.front()));
        tail.held.pop_front();
    }

    deliver.push_back(std::move(chunk));
}

namespace voice_detail {

namespace {

void mark_settled(voice_runtime &runtime, const std::string &path) {
    std::lock_guard<std::mutex> lock(runtime.mutex);

    if (std::find(runtime.settled.begin(), runtime.settled.end(), path) ==
        runtime.settled.end()) {
        runtime.settled.push_back(path);
    }
}

void push_chunk(voice_runtime &runtime, const voice_request &request,
                std::uint32_t sample_rate, std::vector<std::int16_t> samples,
                bool last) {
    voice_chunk chunk;
    chunk.speaker = request.speaker;
    chunk.scene = request.scene;
    chunk.utterance = request.utterance;
    chunk.sample_rate = sample_rate;
    chunk.frame_count = static_cast<std::uint32_t>(samples.size());
    chunk.last = last;
    chunk.samples = std::move(samples);

    std::vector<voice_chunk> deliver;
    voice_tail_process(runtime.voice_tail_state, std::move(chunk), deliver);

    for (voice_chunk &out : deliver) {
        apply_voice_normalizer(runtime.voice_loudness, out.samples,
                               out.sample_rate);
    }

    std::lock_guard<std::mutex> lock(runtime.mutex);

    if (runtime.stopping) {
        return;
    }

    for (voice_chunk &out : deliver) {
        runtime.results.push_back(std::move(out));
    }

    runtime.condition.notify_all();
}

bool translate_stage(voice_runtime &runtime, engine::inference::bridge *model,
                     const voice_request &request, std::string &speech) {
    std::string out_text;
    bool ok = false;

    if (runtime.mt_online) {
        emit_status(runtime, request, voice_status::Translating);

        ok = translate_online(
            *runtime.online_client, runtime.online_config, request.text,
            request.target_language, request.terms.data(), request.terms.size(),
            [&runtime]() { return runtime.is_cancelled(); }, out_text);
    } else if (model != nullptr) {
        const bool ready = model->translation_ready();

        if (ready) {
            emit_status(runtime, request, voice_status::Translating);
        }

        ok = ready &&
             model->translate(
                 request.text, request.target_language, request.terms.data(),
                 request.terms.size(),
                 [&runtime]() { return runtime.is_cancelled(); },

                 out_text) &&
             !out_text.empty();
    }

    if (!ok) {
        if (!runtime.is_cancelled()) {
            engine::core::log_warning(engine::i18n::key::logTranslationDropped);
        }

        return false;
    }

    speech = std::move(out_text);
    return true;
}

std::uint32_t synthesize_stage(voice_runtime &runtime,
                               engine::inference::bridge *model,
                               const voice_request &request,
                               const std::string &speech,
                               const std::string &voice_id) {
    emit_status(runtime, request, voice_status::Synthesizing);

    std::uint32_t sample_rate = 0;
    bool emitted = false;
    bool synthesized = false;

    if (runtime.tts_online) {
        synthesized = synthesize_online(
            *runtime.online_client, runtime.online_config, speech, voice_id,
            [&runtime]() { return runtime.is_cancelled(); },

            [&runtime, &request, &sample_rate,
             &emitted](std::vector<std::int16_t> pcm, std::uint32_t rate) {
                sample_rate = rate;
                emitted = true;
                push_chunk(runtime, request, rate, std::move(pcm), false);
            });
    } else {
        synthesized = model->synthesize_stream(
            speech, request.language, request.speaker_path,
            [&runtime]() { return runtime.is_cancelled(); },

            [&runtime, &request, &sample_rate,
             &emitted](const float *samples, std::size_t frame_count,
                       std::int32_t rate) {
                if (runtime.is_cancelled() || samples == nullptr ||
                    frame_count == 0 || rate <= 0) {
                    return;
                }

                sample_rate = static_cast<std::uint32_t>(rate);
                emitted = true;

                push_chunk(runtime, request, sample_rate,
                           to_pcm16(samples, frame_count), false);
            });
    }

    if (!synthesized && !emitted && !runtime.is_cancelled()) {
        engine::core::log_warning(engine::i18n::key::logSynthesisDropped);
    }

    return sample_rate;
}

} // namespace

void record_failure(voice_runtime &runtime, const std::string &path,
                    const std::string &reason) {
    {
        const std::lock_guard<std::mutex> lock(runtime.mutex);

        if (std::find(runtime.failures.begin(), runtime.failures.end(), path) !=
            runtime.failures.end()) {
            return;
        }

        runtime.failures.push_back(path);
        runtime.failure_reason = reason;
    }

    if (reason.empty()) {
        engine::core::log_error(engine::i18n::key::logVoicePrepareFailed,
                                path.c_str());
    } else {
        engine::core::log_error(engine::i18n::key::logVoiceCloneFailedReason,
                                path.c_str(), reason.c_str());
    }
}

bool make_voiceprint(voice_runtime &runtime, engine::inference::bridge &model,
                     const std::string &path) {
    if (path.empty() || runtime.is_cancelled()) {
        return false;
    }

    const auto cancel = [&runtime]() { return runtime.is_cancelled(); };

    bool made = false;

    // A print that throws still has to settle: the host's voice gate waits for
    // this print and would otherwise hold every peer forever.
    try {
        const std::optional<engine::core::sha256_digest> sample =
            model.speaker_digest(path);

        const std::optional<engine::core::sha256_digest> encoder =
            model.model_digest();

        const bool swappable = sample.has_value() && encoder.has_value() &&
                               runtime.voiceprints != nullptr &&
                               model.voice_print_transferable();

        if (swappable) {
            std::vector<float> voice_print;

            if (runtime.voiceprints->load(*sample, *encoder, voice_print) &&
                model.inject_speaker(path, voice_print)) {
                engine::core::log_info(engine::i18n::key::logVoiceprintRestored,
                                       path.c_str());

                made = true;
            } else if (!runtime.is_cancelled()) {
                made = model.extract_speaker(path, cancel, voice_print);

                if (made) {
                    runtime.voiceprints->store(*sample, *encoder, voice_print);
                }
            }
        } else if (!runtime.is_cancelled()) {
            made = model.prepare_speaker(path, cancel);
        }
    } catch (...) {
        if (!runtime.is_cancelled()) {
            mark_settled(runtime, path);
        }

        throw;
    }

    if (!runtime.is_cancelled()) {
        mark_settled(runtime, path);
    }

    return made;
}

std::string ensure_cloned(voice_runtime &runtime, const std::string &path) {
    std::string error;

    const std::string voice_id = ensure_online_voice(
        *runtime.online_client, runtime.online_config, path, runtime.voice_ids,
        [&runtime]() { return runtime.is_cancelled(); }, &error);

    if (!runtime.is_cancelled()) {
        mark_settled(runtime, path);

        if (voice_id.empty() && !error.empty()) {
            record_failure(runtime, path, error);
        }
    }

    return voice_id;
}

void emit_status(voice_runtime &runtime, const voice_request &request,
                 voice_status status) {
    const std::lock_guard<std::mutex> lock(runtime.mutex);

    if (runtime.statuses.size() >= status_capacity) {
        runtime.statuses.pop_front();
    }

    runtime.statuses.push_back(
        voice_status_event{request.speaker, request.scene, status});
}

void run_request(voice_runtime &runtime, engine::inference::bridge *model,
                 const voice_request &request) {
    std::string voice_id;

    if (runtime.tts_online) {
        voice_id = ensure_cloned(runtime, request.speaker_path);

        if (voice_id.empty()) {
            if (!runtime.is_cancelled()) {
                engine::core::log_warning(
                    engine::i18n::key::logSynthesisDropped);

                push_chunk(runtime, request, 0, {}, true);
            }

            return;
        }
    } else {
        make_voiceprint(runtime, *model, request.speaker_path);
    }

    std::string speech = request.text;

    if (!request.target_language.empty() &&
        !translate_stage(runtime, model, request, speech)) {
        return;
    }

    const std::uint32_t sample_rate =
        synthesize_stage(runtime, model, request, speech, voice_id);

    if (runtime.is_cancelled()) {
        return;
    }

    push_chunk(runtime, request, sample_rate, {}, true);
}

} // namespace voice_detail

} // namespace mano::game::assets
