#include "manotete/game/ui/script_voice.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_voice_eligibility.h"
#include "manotete/game/ui/script_voice_plan.h"

namespace manotete::game::ui::script_voice {

enum class failure { None = 0, Asset, Backend };

/** Everything a worker needs, captured on the main thread before submission. */
struct voice_job {
    std::size_t scene_index = 0;
    std::size_t line_index = 0;
    std::string script_id;
    std::string text;
    std::string voice_sample;
    std::string reference_id;
    std::string language;
    std::string target_language;
    std::vector<engine::inference::term> terms;
    std::string voice_rel;
    std::string voice_abs;
    std::string voice_dir_abs;
    bool tts_online = false;
    bool mt_online = false;
    data::tts_tone tone = data::tts_tone::Default;
    assets::voice_online_config online_config;
    std::shared_ptr<std::atomic<bool>> cancelled;

    failure error = failure::None;
    std::string spoken_text;
};

/** The editor's background voice work: the jobs still running, the jobs waiting
    to be collected, and the backend session they reuse. The game owns exactly
    one, so a worker always finishes before the bridge it used is released. */
struct job_manager {
    std::mutex mutex;
    std::condition_variable finished;
    std::shared_ptr<std::atomic<bool>> cancelled;
    std::vector<std::shared_ptr<voice_job>> running;
    std::deque<std::shared_ptr<voice_job>> done;

    std::mutex backend_mutex;

    std::shared_ptr<engine::inference::bridge> local_bridge;

    /** Whether `local_bridge` hosts only the translation model, which is enough
        while speech runs online; a later speech job replaces it with a full
        session, because loading the speech models into it would waste VRAM. */
    bool bridge_translation_only = false;

    std::shared_ptr<engine::online::dashscope_client> online_client;
    std::map<std::string, std::string> online_voices;
    std::atomic<int> phase{0};
    std::size_t failed = 0;
    std::size_t asset_failed = 0;

    /** Last stage line handed to the editor, so a redraw only reformats the
        status when the worker moved to another step or the count changed. */
    int status_phase = -1;

    std::size_t status_line = 0;
    std::size_t status_total = 0;
};

namespace {

/** The worker stage shown to the editor while a voice job runs. */
enum class phase {
    Idle = 0,
    LoadModel,
    LoadTranslation,
    Translate,
    Prepare,
    Synthesize,
    Encode
};

job_manager *find_jobs(core::state &game) {
    return game.script_voice_jobs.get();
}

job_manager &jobs(core::state &game) {
    if (game.script_voice_jobs == nullptr) {
        game.script_voice_jobs = std::make_shared<job_manager>();
    }

    return *game.script_voice_jobs;
}

void set_phase(job_manager &state, phase value) {
    state.phase.store(static_cast<int>(value), std::memory_order_relaxed);
}

std::string_view phase_key(phase value) {
    switch (value) {
    case phase::LoadModel:
        return engine::i18n::key::scriptVoiceStepLoadModel;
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

/** The pool that runs `job`: online and translation work never waits behind
    local inference. */
engine::core::task_pool *job_pool(core::state &game, const voice_job &job) {
    return job.tts_online || job.mt_online ? game.online_tasks.get()
                                           : game.tasks.get();
}

assets::voice_online_config online_config_of(const core::state &game) {
    assets::voice_online_config config;

    config.tts_provider = game.settings.online_tts_provider;

    config.tts_key = engine::online::resolve_api_key(
        game.settings.online_tts_provider, game.settings.online_tts_key);

    config.tts_model = game.settings.online_tts_model;

    config.mt_provider = game.settings.online_mt_provider;

    config.mt_key = engine::online::resolve_api_key(
        game.settings.online_mt_provider, game.settings.online_mt_key);

    config.mt_model = game.settings.online_mt_model;

    return config;
}

std::shared_ptr<voice_job>
make_job(core::state &game, const data::script_document &script,
         std::size_t scene_index, std::size_t line_index,
         const std::shared_ptr<std::atomic<bool>> &cancelled) {
    const data::script_line &line =
        script.scenes[scene_index].lines[line_index];

    const std::string voice_name =
        data::script_voice_name(scene_index, line_index);

    auto job = std::make_shared<voice_job>();

    job->scene_index = scene_index;
    job->line_index = line_index;
    job->script_id = script.id;
    job->text = line.text;
    job->tone = line.tone;

    job->voice_rel = engine::platform::file::join(
        engine::platform::file::join("scripts", script.id),
        engine::platform::file::join("voices", voice_name));

    job->voice_dir_abs =
        engine::platform::file::join(game.data->script_dir(script), "voices");

    job->voice_abs =
        engine::platform::file::join(job->voice_dir_abs, voice_name);

    job->tts_online = game.settings.online_tts || !game.inference_available;
    job->mt_online = game.settings.online_mt || !game.translation_available;
    job->cancelled = cancelled;

    if (job->tts_online || job->mt_online) {
        job->online_config = online_config_of(game);
    }

    const data::character *character = speaker_character(game, line);

    if (character == nullptr ||
        !assets::voice_source_available(
            job->tts_online, job->online_config.tts_provider, character->voice,
            character->fish_audio_voice)) {
        job->error = failure::Asset;
        return job;
    }

    if (!character->voice.empty()) {
        job->voice_sample = game.data->path(character->voice);
    }

    job->reference_id = character->fish_audio_voice;

    speech_plan plan = plan_speech(*character, line.text);

    job->language = std::move(plan.language);
    job->target_language = std::move(plan.target_language);
    job->terms = std::move(plan.terms);

    return job;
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
        floats[index] = static_cast<float>(pcm[index]) / 32767.0f;
    }

    engine::platform::file::make_dir(job.voice_dir_abs);

    engine::media::encode_mp3(job.voice_abs, floats.data(), floats.size(),
                              sample_rate);
}

/** Loads or reuses the local session the job needs, keeping a translation-only
    session alive while speech runs online instead of reloading the speech
    models. */
bool prepare_local_bridge(job_manager &state, voice_job &job,
                          const std::function<bool()> &cancelled) {
    const bool translation = !job.target_language.empty();
    const bool local_translation = translation && !job.mt_online;
    const bool local_speech = !job.tts_online;

    if (!local_speech && !local_translation) {
        return true;
    }

    const bool replace_partial_bridge = state.local_bridge != nullptr &&
                                        local_speech &&
                                        state.bridge_translation_only;

    if (state.local_bridge != nullptr && !replace_partial_bridge) {
        return true;
    }

    state.local_bridge.reset();
    state.bridge_translation_only = false;

    if (local_speech) {
        set_phase(state, phase::LoadModel);

        auto bridge = std::make_unique<engine::inference::bridge>();

        if (!bridge->load_model(cancelled)) {
            job.error = failure::Backend;
            return false;
        }

        state.local_bridge = std::move(bridge);
        return true;
    }

    set_phase(state, phase::LoadTranslation);

    state.local_bridge = engine::inference::bridge::translation_only(cancelled);

    if (state.local_bridge == nullptr) {
        job.error = failure::Backend;
        return false;
    }

    state.bridge_translation_only = true;
    return true;
}

/** Translates `job.text` into `speech`; returns false after setting the job's
    failure when the backend could not produce a translation. */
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
            job.error = failure::Backend;
            return false;
        }
    } else {
        engine::inference::bridge &bridge = *state.local_bridge;

        if (!bridge.translation_ready()) {
            set_phase(state, phase::LoadTranslation);

            if (!bridge.load_translation(cancelled)) {
                job.error = failure::Backend;
                return false;
            }

            set_phase(state, phase::Translate);
        }

        if (!bridge.translate(job.text, job.target_language, job.terms.data(),
                              job.terms.size(), cancelled, translated) ||
            translated.empty()) {
            job.error = failure::Backend;
            return false;
        }
    }

    speech = std::move(translated);
    return true;
}

/** Clones the sample into the configured online voice and streams the speech
    back; reports the failure through the job. */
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
                    engine::i18n::key::logVoiceCloneFailed,
                    job.voice_sample.c_str());
            } else {
                engine::core::log_warning(
                    engine::i18n::key::logVoiceCloneFailedReason,
                    job.voice_sample.c_str(), reason.c_str());
            }
        }

        job.error = failure::Asset;
        return false;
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
        job.error = failure::Backend;
        return false;
    }

    return true;
}

/** Prepares the speaker in the local session and streams the speech back;
    reports the failure through the job. */
bool synthesize_local(job_manager &state, voice_job &job,
                      const std::string &speech,
                      const std::function<bool()> &cancelled,
                      std::vector<std::int16_t> &pcm, int &sample_rate) {
    engine::inference::bridge &bridge = *state.local_bridge;

    if (!bridge.prepare_speaker(job.voice_sample, cancelled)) {
        job.error = failure::Asset;
        return false;
    }

    set_phase(state, phase::Synthesize);

    const bool ok = bridge.synthesize_stream(
        speech, job.language, job.voice_sample, cancelled,
        [&pcm, &sample_rate, &cancelled](
            const float *samples, std::size_t frames, std::int32_t rate) {
            if (cancelled() || samples == nullptr || frames == 0 || rate <= 0) {
                return;
            }

            sample_rate = static_cast<int>(rate);
            pcm.reserve(pcm.size() + frames);

            for (std::size_t index = 0; index < frames; ++index) {
                float value = samples[index];

                if (value > 1.0f) {
                    value = 1.0f;
                } else if (value < -1.0f) {
                    value = -1.0f;
                }

                pcm.push_back(static_cast<std::int16_t>(value * 32767.0f));
            }
        });

    if (!ok || cancelled()) {
        job.error = failure::Backend;
        return false;
    }

    return true;
}

/** Runs one synthesis entirely on a worker; never touches shared game data. */
void run_job(job_manager &state, voice_job &job) {
    const auto cancelled = [&job]() { return job.cancelled->load(); };

    if (job.error != failure::None || cancelled()) {
        return;
    }

    try {
        const std::lock_guard<std::mutex> lock(state.backend_mutex);
        const bool translation = !job.target_language.empty();

        if (!prepare_local_bridge(state, job, cancelled)) {
            return;
        }

        if (job.tts_online || (translation && job.mt_online)) {
            if (state.online_client == nullptr) {
                state.online_client =
                    std::make_unique<engine::online::dashscope_client>();
            }
        }

        std::string speech = job.text;

        if (translation && !translate_speech(state, job, cancelled, speech)) {
            return;
        }

        set_phase(state, phase::Prepare);

        std::vector<std::int16_t> pcm;
        int sample_rate = 0;

        const bool synthesized =
            job.tts_online ? synthesize_online(state, job, speech, cancelled,
                                               pcm, sample_rate)
                           : synthesize_local(state, job, speech, cancelled,
                                              pcm, sample_rate);

        if (!synthesized) {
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

void finish_job(job_manager &state, const std::shared_ptr<voice_job> &job) {
    {
        const std::lock_guard<std::mutex> lock(state.mutex);

        const auto found =
            std::find(state.running.begin(), state.running.end(), job);

        if (found != state.running.end()) {
            state.running.erase(found);
        }

        state.done.push_back(job);
    }

    state.finished.notify_all();
}

void submit_job(core::state &game, job_manager &state,
                const std::shared_ptr<voice_job> &job) {
    {
        const std::lock_guard<std::mutex> lock(state.mutex);
        state.running.push_back(job);
    }

    engine::core::task_pool *pool = job_pool(game, *job);

    if (pool == nullptr || !pool->submit([&state, job]() {
            run_job(state, *job);
            finish_job(state, job);
        })) {
        job->error = failure::Backend;
        finish_job(state, job);
    }
}

void begin_batch(job_manager &state, ui::script_state &view,
                 std::size_t total) {
    state.cancelled = std::make_shared<std::atomic<bool>>(false);
    state.failed = 0;
    state.asset_failed = 0;
    state.status_phase = -1;
    set_phase(state, phase::Idle);
    view.voice_busy = true;
    view.voice_total = total;
    view.voice_done = 0;

    view.voice_status =
        std::string(engine::i18n::tr(engine::i18n::key::scriptVoiceBusy));
}

/** Rebuilds the stage line only when its step or count changed, since the
    editor redraws every frame while the batch runs. */
void set_stage_status(job_manager &state, ui::script_state &view, phase value,
                      std::size_t line, std::size_t total) {
    const int step = static_cast<int>(value);

    if (state.status_phase == step && state.status_line == line &&
        state.status_total == total) {
        return;
    }

    state.status_phase = step;
    state.status_line = line;
    state.status_total = total;

    view.voice_status =
        engine::i18n::format(engine::i18n::key::scriptVoiceStepProgress,
                             engine::i18n::tr(phase_key(value)).data(),
                             static_cast<unsigned long long>(line),
                             static_cast<unsigned long long>(total));
}

} // namespace

void generate(core::state &game, std::size_t scene_index,
              std::size_t line_index) {
    job_manager &state = jobs(game);

    if (game.script_view == nullptr || game.script_view->voice_busy) {
        return;
    }

    const std::size_t index = current_script(game);

    if (index >= game.data->scripts().size()) {
        return;
    }

    const data::script_document &script = game.data->scripts()[index];

    if (scene_index >= script.scenes.size() ||
        line_index >= script.scenes[scene_index].lines.size()) {
        return;
    }

    begin_batch(state, *game.script_view, 1);

    submit_job(
        game, state,
        make_job(game, script, scene_index, line_index, state.cancelled));
}

void generate_all(core::state &game) {
    job_manager &state = jobs(game);

    if (game.script_view == nullptr || game.script_view->voice_busy) {
        return;
    }

    const std::size_t index = current_script(game);

    if (index >= game.data->scripts().size()) {
        return;
    }

    const data::script_document &script = game.data->scripts()[index];
    std::vector<std::pair<std::size_t, std::size_t>> pending;

    for (std::size_t scene_index = 0; scene_index < script.scenes.size();
         ++scene_index) {
        const std::vector<data::script_line> &lines =
            script.scenes[scene_index].lines;

        for (std::size_t line_index = 0; line_index < lines.size();
             ++line_index) {
            if (!line_can_generate(game, lines[line_index])) {
                continue;
            }

            pending.emplace_back(scene_index, line_index);
        }
    }

    if (pending.empty()) {
        return;
    }

    begin_batch(state, *game.script_view, pending.size());

    for (const auto &[scene_index, line_index] : pending) {
        submit_job(
            game, state,
            make_job(game, script, scene_index, line_index, state.cancelled));
    }
}

void remove(core::state &game, std::size_t scene_index,
            std::size_t line_index) {
    const std::size_t index = current_script(game);

    if (index >= game.data->scripts().size()) {
        return;
    }

    data::script_document &script = game.data->scripts()[index];

    if (scene_index >= script.scenes.size() ||
        line_index >= script.scenes[scene_index].lines.size()) {
        return;
    }

    data::script_line &line = script.scenes[scene_index].lines[line_index];
    const std::string voice = line.voice;

    line.voice.clear();
    line.voice_ready = false;
    line.spoken_text.clear();
    game.data->script_save(script);

    if (!voice.empty()) {
        engine::platform::file::remove(game.data->path(voice));
    }
}

void update(core::state &game) {
    job_manager *state_ptr = find_jobs(game);

    if (state_ptr == nullptr) {
        return;
    }

    job_manager &state = *state_ptr;
    std::deque<std::shared_ptr<voice_job>> finished;
    bool running = false;

    {
        const std::lock_guard<std::mutex> lock(state.mutex);
        finished.swap(state.done);
        running = !state.running.empty();
    }

    for (const std::shared_ptr<voice_job> &job : finished) {
        engine::core::task_pool *pool = job_pool(game, *job);

        if (pool != nullptr) {
            pool->poll();
        }
    }

    if (game.script_view == nullptr) {
        return;
    }

    ui::script_state &view = *game.script_view;

    if (!finished.empty()) {
        const std::size_t index = current_script(game);
        bool changed = false;

        for (const std::shared_ptr<voice_job> &job : finished) {
            if (index < game.data->scripts().size()) {
                data::script_document &script = game.data->scripts()[index];

                if (script.id == job->script_id &&
                    job->scene_index < script.scenes.size()) {
                    std::vector<data::script_line> &lines =
                        script.scenes[job->scene_index].lines;

                    if (job->line_index < lines.size() &&
                        job->error == failure::None) {
                        data::script_line &line = lines[job->line_index];

                        line.voice = job->voice_rel;
                        line.voice_ready = true;
                        line.spoken_text = job->spoken_text;
                        changed = true;
                    }
                }
            }

            ++view.voice_done;

            if (job->error == failure::Asset) {
                ++state.asset_failed;
            } else if (job->error != failure::None) {
                ++state.failed;
            }
        }

        if (changed && index < game.data->scripts().size()) {
            game.data->script_save(game.data->scripts()[index]);
        }

        if (!running) {
            if (state.failed > 0) {
                view.voice_status = std::string(
                    engine::i18n::tr(engine::i18n::key::scriptVoiceFailed));
            } else if (state.asset_failed > 0) {
                view.voice_status = std::string(
                    engine::i18n::tr(engine::i18n::key::scriptErrorAsset));
            } else {
                view.voice_status = std::string(
                    engine::i18n::tr(engine::i18n::key::scriptVoiceGenerated));
            }
        }
    }

    view.voice_busy = running;

    if (running) {
        set_stage_status(
            state, view,
            static_cast<phase>(state.phase.load(std::memory_order_relaxed)),
            std::min(view.voice_done + 1, view.voice_total), view.voice_total);
    }
}

void cancel(core::state &game) {
    job_manager *state_ptr = find_jobs(game);

    if (state_ptr == nullptr) {
        return;
    }

    job_manager &state = *state_ptr;

    {
        std::unique_lock<std::mutex> lock(state.mutex);

        if (state.cancelled != nullptr) {
            state.cancelled->store(true);

            state.finished.wait(lock,
                                [&state]() { return state.running.empty(); });

            state.done.clear();
            state.cancelled.reset();
            state.status_phase = -1;
        }
    }

    if (game.online_tasks != nullptr) {
        while (game.online_tasks->poll()) {
        }
    }

    if (game.tasks != nullptr) {
        while (game.tasks->poll()) {
        }
    }

    {
        const std::lock_guard<std::mutex> lock(state.backend_mutex);

        state.local_bridge.reset();
        state.bridge_translation_only = false;
    }

    if (game.script_view != nullptr) {
        ui::script_state &view = *game.script_view;
        view.voice_busy = false;
        view.voice_total = 0;
        view.voice_done = 0;
        view.voice_status.clear();
    }
}

} // namespace manotete::game::ui::script_voice
