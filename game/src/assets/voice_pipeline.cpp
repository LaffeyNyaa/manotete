#include "manotete/game/assets/voice_pipeline.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <mutex>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/game/assets/online_voice.h"

namespace manotete::game::assets::voice_detail {
namespace {
struct voice_pipeline_io {
    static void mark_settled(voice_runtime &runtime, const std::string &path) {
        std::scoped_lock lock(runtime.mutex);

        if (std::ranges::find(runtime.settled, path) == runtime.settled.end()) {
            runtime.settled.push_back(path);
        }
    }

    static void push_chunk(voice_runtime &runtime, const voice_request &request,
                           engine::media::voice_loudness_lock &loudness,
                           std::uint32_t sample_rate,
                           std::vector<std::int16_t> samples, bool last) {
        voice_chunk chunk;
        chunk.speaker = request.speaker;
        chunk.scene = request.scene;
        chunk.utterance = request.utterance;
        chunk.sample_rate = sample_rate;
        chunk.frame_count = static_cast<std::uint32_t>(samples.size());
        chunk.last = last;
        chunk.samples = std::move(samples);

        // Online services stream exactly the speech they produced, so holding a
        // quiet chunk back would cut real final consonants and devoiced endings
        // along with the closing chunk; normalization scales the gain only, and
        // chunks delivered before the utterance's gain locks pass at unity, so
        // measurement never delays the stream.
        engine::media::voice_normalizer::normalize_chunk(
            loudness, chunk.samples, chunk.sample_rate, last);

        const std::scoped_lock lock(runtime.mutex);

        if (runtime.stopping) {
            return;
        }

        runtime.results.push_back(std::move(chunk));
        runtime.condition.notify_all();
    }

    static bool translate_stage(voice_runtime &runtime,
                                engine::inference::bridge *model,
                                const voice_request &request,
                                std::string &speech) {
        std::string out_text;
        bool ok = false;

        if (runtime.mt_online) {
            voice_pipeline::emit_status(runtime, request,
                                        voice_status::Translating);

            ok = online_voice_io::translate_online(
                *runtime.online_client, runtime.online_config, request.text,
                request.target_language, request.terms.data(),
                request.terms.size(),
                [&runtime] { return runtime.is_cancelled(); }, out_text);
        } else if (model != nullptr) {
            const bool ready = model->translation_ready();

            if (ready) {
                voice_pipeline::emit_status(runtime, request,
                                            voice_status::Translating);
            }

            ok = ready &&
                 model->translate(
                     request.text, request.target_language,
                     request.terms.data(), request.terms.size(),
                     [&runtime] { return runtime.is_cancelled(); }, out_text) &&
                 !out_text.empty();
        }

        if (!ok) {
            if (!runtime.is_cancelled()) {
                engine::core::log_warning(
                    engine::i18n::key::logTranslationDropped);
            }

            return false;
        }

        speech = std::move(out_text);
        return true;
    }

    static std::uint32_t
    synthesize_stage(voice_runtime &runtime, const voice_request &request,
                     engine::media::voice_loudness_lock &loudness,
                     const std::string &speech, const std::string &voice_id) {
        voice_pipeline::emit_status(runtime, request,
                                    voice_status::Synthesizing);

        std::uint32_t sample_rate = 0;
        bool emitted = false;

        const bool synthesized = online_voice_io::synthesize_online(
            *runtime.online_client, runtime.online_config, speech, voice_id,
            request.target_language.empty() ? std::string{} : request.language,
            request.tone, [&runtime] { return runtime.is_cancelled(); },
            [&runtime, &request, &loudness, &sample_rate,
             &emitted](std::vector<std::int16_t> pcm, std::uint32_t rate) {
                sample_rate = rate;
                emitted = true;

                push_chunk(runtime, request, loudness, rate, std::move(pcm),
                           false);
            });

        if (!synthesized && !emitted && !runtime.is_cancelled()) {
            engine::core::log_warning(engine::i18n::key::logSynthesisDropped);
        }

        return sample_rate;
    }
};
} // namespace

void voice_pipeline::record_failure(voice_runtime &runtime,
                                    const std::string &path,
                                    const std::string &reason) {
    {
        const std::scoped_lock lock(runtime.mutex);

        if (std::ranges::find(runtime.failures, path) !=
            runtime.failures.end()) {
            return;
        }

        runtime.failures.push_back(path);
        runtime.failure_reason = reason;
    }

    engine::core::log_error(engine::i18n::key::logVoiceCloneFailedReason,
                            path.c_str(), reason.c_str());
}

std::string voice_pipeline::ensure_cloned(voice_runtime &runtime,
                                          const std::string &path) {
    std::string error;

    const std::string voice_id = online_voice_io::ensure_online_voice(
        *runtime.online_client, runtime.online_config, path, runtime.voice_ids,
        [&runtime] { return runtime.is_cancelled(); }, &error);

    if (!runtime.is_cancelled()) {
        voice_pipeline_io::mark_settled(runtime, path);

        if (voice_id.empty() && !error.empty()) {
            voice_pipeline::record_failure(runtime, path, error);
        }
    }

    return voice_id;
}

void voice_pipeline::emit_status(voice_runtime &runtime,
                                 const voice_request &request,
                                 voice_status status) {
    const std::scoped_lock lock(runtime.mutex);

    if (runtime.statuses.size() >= status_capacity) {
        runtime.statuses.pop_front();
    }

    runtime.statuses.push_back(voice_status_event{
        .speaker = request.speaker,
        .scene = request.scene,
        .status = status,
    });
}

void voice_pipeline::run_request(voice_runtime &runtime,
                                 engine::inference::bridge *model,
                                 const voice_request &request) {
    std::uint32_t sample_rate = 0;

    // One gain for the whole utterance, fixed by its first measurable chunk
    // and reused by every later chunk: a per-chunk tracker moved the loudness
    // while the listener was still hearing the same sentence, and that swing
    // is what players report as voices rising and falling mid-line.
    engine::media::voice_loudness_lock loudness;

    try {
        bool speak = true;
        std::string voice_id;

        if (!request.reference_id.empty()) {
            voice_id = online_voice_io::ensure_online_voice(
                *runtime.online_client, runtime.online_config,
                request.speaker_path, runtime.voice_ids,
                [&runtime] { return runtime.is_cancelled(); }, nullptr,
                request.reference_id);
        } else {
            voice_id =
                voice_pipeline::ensure_cloned(runtime, request.speaker_path);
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
                voice_pipeline_io::translate_stage(runtime, model, request,
                                                   speech)) {
                sample_rate = voice_pipeline_io::synthesize_stage(
                    runtime, request, loudness, speech, voice_id);
            }
        }
    } catch (const std::exception &error) {
        engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                error.what());
    } catch (...) {
        engine::core::log_error(engine::i18n::key::logUnexpectedErrorUnknown);
    }

    voice_pipeline_io::push_chunk(runtime, request, loudness, sample_rate, {},
                                  true);
}
} // namespace manotete::game::assets::voice_detail
