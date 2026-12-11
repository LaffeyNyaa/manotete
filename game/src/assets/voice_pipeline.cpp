#include "manotete/game/assets/voice_pipeline.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/game/assets/online_voice.h"

namespace manotete::game::assets {
namespace {
/** Duration-driven gain, because online services stream short chunks. */
const float voice_smooth = 0.3f;

const float voice_smooth_fall = 0.6f;

const float voice_smooth_rise = 2.0f;

const float voice_hold_rms = 0.10f;

const float voice_hold_time = 0.5f;

/** Stateful across calls so loudness stays consistent within and across
    utterances; `sample_rate` converts the chunk length to seconds. */
void apply_voice_normalizer(voice_detail::voice_normalizer &normalizer,
                            std::vector<std::int16_t> &pcm,
                            std::uint32_t sample_rate) {
    if (pcm.empty()) {
        return;
    }

    const float rms = engine::media::pcm16_rms(pcm.data(), pcm.size());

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

    engine::media::apply_loudness_gain(pcm, normalizer.gain);
}
} // namespace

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

    /** Online services stream exactly the speech they produced, so holding a
        quiet chunk back would cut real final consonants and devoiced endings
        along with the closing chunk. */
    apply_voice_normalizer(runtime.voice_loudness, chunk.samples,
                           chunk.sample_rate);

    const std::lock_guard<std::mutex> lock(runtime.mutex);

    if (runtime.stopping) {
        return;
    }

    runtime.results.push_back(std::move(chunk));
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
                               const voice_request &request,
                               const std::string &speech,
                               const std::string &voice_id) {
    emit_status(runtime, request, voice_status::Synthesizing);

    std::uint32_t sample_rate = 0;
    bool emitted = false;

    const bool synthesized = synthesize_online(
        *runtime.online_client, runtime.online_config, speech, voice_id,
        request.target_language.empty() ? std::string{} : request.language,

        request.tone,

        [&runtime]() { return runtime.is_cancelled(); },

        [&runtime, &request, &sample_rate,
         &emitted](std::vector<std::int16_t> pcm, std::uint32_t rate) {
            sample_rate = rate;
            emitted = true;
            push_chunk(runtime, request, rate, std::move(pcm), false);
        });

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

    engine::core::log_error(engine::i18n::key::logVoiceCloneFailedReason,
                            path.c_str(), reason.c_str());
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
    std::uint32_t sample_rate = 0;

    try {
        bool speak = true;
        std::string voice_id;

        if (!request.reference_id.empty()) {
            voice_id = ensure_online_voice(
                *runtime.online_client, runtime.online_config,
                request.speaker_path, runtime.voice_ids,
                [&runtime]() { return runtime.is_cancelled(); }, nullptr,

                request.reference_id);
        } else {
            voice_id = ensure_cloned(runtime, request.speaker_path);
        }

        if (voice_id.empty()) {
            if (!runtime.is_cancelled()) {
                engine::core::log_warning(
                    engine::i18n::key::logSynthesisDropped);
            }

            speak = false;
        }

        if (speak) {
            std::string speech = request.text;

            if (request.target_language.empty() ||
                translate_stage(runtime, model, request, speech)) {
                sample_rate =
                    synthesize_stage(runtime, request, speech, voice_id);
            }
        }
    } catch (const std::exception &error) {
        engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                error.what());
    } catch (...) {
        engine::core::log_error(engine::i18n::key::logUnexpectedErrorUnknown);
    }

    push_chunk(runtime, request, sample_rate, {}, true);
}
} // namespace voice_detail
} // namespace manotete::game::assets
