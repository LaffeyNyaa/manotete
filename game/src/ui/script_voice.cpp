#include "manotete/game/ui/script_voice.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/task.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_voice_eligibility.h"
#include "manotete/game/ui/script_voice_job.h"
#include "manotete/game/ui/script_voice_plan.h"

namespace manotete::game::ui::script_voice {
namespace {
job_manager *find_jobs(core::state &game) {
    return game.script_voice_jobs.get();
}

job_manager &jobs(core::state &game) {
    if (game.script_voice_jobs == nullptr) {
        game.script_voice_jobs = std::make_shared<job_manager>();
    }

    return *game.script_voice_jobs;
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

            job->tts_online, {job->online_config.tts_provider, character->voice,
                              character->fish_audio_voice})) {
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

void finish_job(job_manager &state, const std::shared_ptr<voice_job> &job) {
    {
        const std::lock_guard<std::mutex> lock(state.mutex);

        std::erase(state.running, job);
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

    const std::string phase{engine::i18n::tr(phase_key(value))};

    view.voice_status = engine::i18n::format(
        engine::i18n::key::scriptVoiceStepProgress, phase.c_str(),
        static_cast<unsigned long long>(line),
        static_cast<unsigned long long>(total));
}

/** Polls the pools the finished jobs came from before their results are read,
    because the pool is what finalises a submitted worker. */
void poll_finished_pools(
    core::state &game, const std::deque<std::shared_ptr<voice_job>> &finished) {
    for (const std::shared_ptr<voice_job> &job : finished) {
        engine::core::task_pool *pool = job_pool(game, *job);

        if (pool != nullptr) {
            pool->poll();
        }
    }
}

/** Stores a finished job's voice into its line; false when the editor moved to
    another script, the line is gone, or the job failed. */
bool store_finished_line(data::script_document *script, const voice_job &job) {
    if (script == nullptr || script->id != job.script_id ||
        job.scene_index >= script->scenes.size()) {
        return false;
    }

    std::vector<data::script_line> &lines =
        script->scenes[job.scene_index].lines;

    if (job.line_index >= lines.size() || job.error != failure::None) {
        return false;
    }

    data::script_line &line = lines[job.line_index];

    line.voice = job.voice_rel;
    line.voice_ready = true;
    line.spoken_text = job.spoken_text;

    return true;
}

void count_failure(job_manager &state, const voice_job &job) {
    if (job.error == failure::Asset) {
        ++state.asset_failed;
    } else if (job.error != failure::None) {
        ++state.failed;
    }
}

/** The line shown once the batch finished: a backend failure wins over a
    missing asset, and a clean batch reports success. */
std::string_view result_status_key(const job_manager &state) {
    if (state.failed > 0) {
        return engine::i18n::key::scriptVoiceFailed;
    }

    if (state.asset_failed > 0) {
        return engine::i18n::key::scriptErrorAsset;
    }

    return engine::i18n::key::scriptVoiceGenerated;
}

/** Collects every finished job into its line and, once the last one is in,
    replaces the per-step status with the batch's outcome. */
void collect_finished(core::state &game, job_manager &state,
                      ui::script_state &view,
                      const std::deque<std::shared_ptr<voice_job>> &finished,
                      bool running) {
    const std::size_t index = current_script(game);

    data::script_document *script = index < game.data->scripts().size()
                                        ? &game.data->scripts()[index]
                                        : nullptr;

    bool changed = false;

    for (const std::shared_ptr<voice_job> &job : finished) {
        if (store_finished_line(script, *job)) {
            changed = true;
        }

        ++view.voice_done;

        count_failure(state, *job);
    }

    if (changed) {
        game.data->script_save(*script);
    }

    if (running) {
        return;
    }

    view.voice_status = std::string(engine::i18n::tr(result_status_key(state)));
}
} // namespace

void generate(core::state &game, const script_line_target &target) {
    const std::size_t scene_index = target.scene_index;
    const std::size_t line_index = target.line_index;

    job_manager &state = jobs(game);
    const std::size_t index = current_script(game);

    if (game.script_view == nullptr || game.script_view->voice_busy ||
        index >= game.data->scripts().size()) {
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
    const std::size_t index = current_script(game);

    if (game.script_view == nullptr || game.script_view->voice_busy ||
        index >= game.data->scripts().size()) {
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
            if (line_can_generate(game, lines[line_index])) {
                pending.emplace_back(scene_index, line_index);
            }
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

void remove(core::state &game, const script_line_target &target) {
    const std::size_t scene_index = target.scene_index;
    const std::size_t line_index = target.line_index;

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

    poll_finished_pools(game, finished);

    if (game.script_view == nullptr) {
        return;
    }

    ui::script_state &view = *game.script_view;

    if (!finished.empty()) {
        collect_finished(game, state, view, finished, running);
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

    // Both pools must finish what they still hold before their session drops;
    // online first, so its socket closes before the local models go.
    const auto drain = [](engine::core::task_pool *pool) {
        while (pool != nullptr && pool->poll()) {
        }
    };

    drain(game.online_tasks.get());
    drain(game.tasks.get());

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
