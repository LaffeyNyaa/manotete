#include "manotete/game/assets/voice_pipeline.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <mutex>
#include <ranges>
#include <string>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice_stages.h"

namespace manotete::game::assets::voice_detail {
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
        voice_stages::mark_settled(runtime, path);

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
                voice_stages::translate_stage(runtime, model, request,
                                              speech)) {
                sample_rate = voice_stages::synthesize_stage(
                    runtime, request, loudness, speech, voice_id);
            }
        }
    } catch (const std::exception &error) {
        engine::core::log_error(engine::i18n::key::logUnexpectedError,
                                error.what());
    } catch (...) {
        engine::core::log_error(engine::i18n::key::logUnexpectedErrorUnknown);
    }

    voice_stages::push_chunk(runtime, request, loudness, sample_rate, {}, true);
}
} // namespace manotete::game::assets::voice_detail
