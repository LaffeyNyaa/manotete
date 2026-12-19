#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/ui/script_voice_job.h"

namespace manotete::game::ui::script_voice {
void set_phase(job_manager &state, phase value) {
    state.phase.store(static_cast<int>(value), std::memory_order_relaxed);
}

std::string_view phase_key(phase value) {
    switch (value) {
    case phase::LoadTranslation:
        return engine::i18n::key::scriptVoiceStepLoadTranslation;
    case phase::Translate:
        return engine::i18n::key::scriptVoiceStepTranslate;
    case phase::Prepare:
        return engine::i18n::key::scriptVoiceStepPrepare;
    case phase::Synthesize:
        return engine::i18n::key::scriptVoiceStepSynthesize;
    case phase::Encode:
        return engine::i18n::key::scriptVoiceStepEncode;
    default:
        return engine::i18n::key::scriptVoiceBusy;
    }
}

namespace {
/// Marks the job with its failure and reports the stage as not done, so a
/// caller reads `return fail(job, failure::Backend);` instead of restating the
/// two-step convention at every exit.
bool fail(voice_job &job, failure value) {
    job.error = value;
    return false;
}

void encode_speech(voice_job &job, std::vector<std::int16_t> &pcm,
                   int sample_rate) {
    if (pcm.empty() || sample_rate <= 0) {
        job.error = failure::Backend;
        return;
    }

    // Live playback normalizes each chunk at push_chunk; a saved voice needs
    // the same gain applied once before encoding, or it plays back quieter.
    engine::media::normalize_voice_clip(pcm.data(), pcm.size());

    std::vector<float> floats(pcm.size());

    for (std::size_t index = 0; index < pcm.size(); ++index) {
        floats.at(index) = static_cast<float>(pcm.at(index)) / 32767.0F;
    }

    engine::platform::file::make_dir(job.voice_dir_abs);

    // Encoding lands on a staging sibling and becomes the voice only once the
    // whole file is there: a second window that is playing this preset would
    // otherwise read an mp3 whose header has not been written yet.
    const std::string staged = engine::platform::file::temp_path(job.voice_abs);

    try {
        engine::media::encode_mp3(staged, floats.data(), floats.size(),
                                  sample_rate);
    } catch (...) {
        engine::platform::file::remove_quiet(staged);
        throw;
    }

    if (!engine::platform::file::rename(
            {.source = staged, .destination = job.voice_abs})) {
        engine::platform::file::remove_quiet(staged);
        job.error = failure::Asset;
    }
}

/// Opens the local translation session a job that chose the local backend
/// needs, or reuses the one an earlier job of this batch already opened, so the
/// batch pays for the model load once.
bool prepare_local_bridge(job_manager &state, voice_job &job,
                          const std::function<bool()> &cancelled) {
    const bool local_translation =
        !job.target_language.empty() && !job.mt_online;

    if (!local_translation || state.local_bridge != nullptr) {
        return true;
    }

    set_phase(state, phase::LoadTranslation);

    state.local_bridge = engine::inference::bridge::translation_only(cancelled);

    if (state.local_bridge == nullptr) {
        return fail(job, failure::Backend);
    }

    return true;
}

/// Translates `job.text` into `speech`; returns false after setting the job's
/// failure when the backend could not produce a translation.
bool translate_speech(job_manager &state, voice_job &job,
                      const std::function<bool()> &cancelled,
                      std::string &speech) {
    set_phase(state, phase::Translate);

    std::string translated;

    if (job.mt_online) {
        if (!assets::translate_online(*state.online_client, job.online_config,
                                      job.text, job.target_language,
                                      job.terms.data(), job.terms.size(),
                                      cancelled, translated)) {
            return fail(job, failure::Backend);
        }
    } else {
        engine::inference::bridge &bridge = *state.local_bridge;

        if (!bridge.translation_ready()) {
            set_phase(state, phase::LoadTranslation);

            if (!bridge.load_translation(cancelled)) {
                return fail(job, failure::Backend);
            }

            set_phase(state, phase::Translate);
        }

        if (!bridge.translate(job.text, job.target_language, job.terms.data(),
                              job.terms.size(), cancelled, translated) ||
            translated.empty()) {
            return fail(job, failure::Backend);
        }
    }

    speech = std::move(translated);
    return true;
}

/// Clones the sample into the configured online voice and streams the speech
/// back; reports the failure through the job.
bool synthesize_online(job_manager &state, voice_job &job,
                       const std::string &speech,
                       const std::function<bool()> &cancelled,
                       std::vector<std::int16_t> &pcm, int &sample_rate) {
    std::string reason;

    const std::string voice_id = assets::ensure_online_voice(
        *state.online_client, job.online_config, job.voice_sample,
        state.online_voices, cancelled, &reason, job.reference_id);

    if (voice_id.empty()) {
        if (!cancelled()) {
            if (reason.empty()) {
                engine::core::log_warning(
                    engine::i18n::key::logVoiceCloneFailed, job.voice_sample);
            } else {
                engine::core::log_warning(
                    engine::i18n::key::logVoiceCloneFailedReason,
                    job.voice_sample, reason);
            }
        }

        return fail(job, failure::Asset);
    }

    set_phase(state, phase::Synthesize);

    assets::synthesize_online(
        *state.online_client, job.online_config, speech, voice_id,
        job.target_language.empty() ? std::string{} : job.language, job.tone,
        cancelled,
        [&pcm, &sample_rate](std::vector<std::int16_t> chunk,
                             std::uint32_t rate) {
            if (sample_rate == 0) {
                sample_rate = static_cast<int>(rate);
            }

            pcm.insert(pcm.end(), chunk.begin(), chunk.end());
        });

    if (cancelled() || pcm.empty() || sample_rate <= 0) {
        return fail(job, failure::Backend);
    }

    return true;
}
} // namespace

void run_job(job_manager &state, voice_job &job) {
    const auto cancelled = [&job] { return job.cancelled->load(); };

    if (job.error != failure::None || cancelled()) {
        return;
    }

    try {
        const std::scoped_lock lock(state.backend_mutex);
        const bool translation = !job.target_language.empty();

        if (!prepare_local_bridge(state, job, cancelled)) {
            return;
        }

        if (state.online_client == nullptr) {
            state.online_client =
                std::make_unique<engine::online::dashscope_client>();
        }

        std::string speech = job.text;

        if (translation && !translate_speech(state, job, cancelled, speech)) {
            return;
        }

        set_phase(state, phase::Prepare);

        std::vector<std::int16_t> pcm;
        int sample_rate = 0;

        if (!synthesize_online(state, job, speech, cancelled, pcm,
                               sample_rate)) {
            return;
        }

        job.spoken_text = std::move(speech);
        set_phase(state, phase::Encode);
        encode_speech(job, pcm, sample_rate);
    } catch (const std::exception &error) {
        engine::core::log_error(engine::i18n::key::logVoiceGenerateFailed,
                                error.what());

        job.error = failure::Backend;
    } catch (...) {
        job.error = failure::Backend;
    }
}
} // namespace manotete::game::ui::script_voice
