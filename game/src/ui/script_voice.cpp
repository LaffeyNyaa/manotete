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
#include <tuple>
#include <utility>
#include <vector>

#include "manotete/engine/core/task_pool.h"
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
#include "manotete/game/ui/script_work_host.h"

namespace manotete::game::ui::script_voice {
namespace {
struct script_voice_local {
    static job_manager *find_jobs(core::game &game);
    static job_manager &jobs(core::game &game);

    static std::shared_ptr<voice_job>
    make_job(core::game &game, const data::script_document &script,
             std::size_t scene_index, std::size_t line_index,
             const std::shared_ptr<std::atomic<bool>> &cancelled);

    static void

    submit_job(core::game &game, script_voice::job_manager &state,
               const std::shared_ptr<script_voice::voice_job> &job);

    static void poll_finished_pool(core::game &game);

    static void collect_finished(
        core::game &game, script_voice::job_manager &state,
        ui::script_state &view,
        const std::deque<std::shared_ptr<script_voice::voice_job>> &finished,
        bool running);

    static void finish_job(job_manager &state,
                           const std::shared_ptr<voice_job> &job);

    static void begin_batch(job_manager &state, ui::script_state &view,
                            std::size_t total);

    static void set_stage_status(job_manager &state, ui::script_state &view,
                                 phase value, std::size_t line,
                                 std::size_t total);

    static bool store_finished_line(data::script_document *script,
                                    const voice_job &job);

    static void count_failure(job_manager &state, const voice_job &job);
};
} // namespace
} // namespace manotete::game::ui::script_voice

namespace manotete::game::ui::script_voice {
namespace {
job_manager *script_voice_local::find_jobs(core::game &game) {
    return game.script_voice_jobs().get();
}

job_manager &script_voice_local::jobs(core::game &game) {
    if (game.script_voice_jobs() == nullptr) {
        game.set_script_voice_jobs(std::make_shared<job_manager>());
    }

    return *game.script_voice_jobs();
}

/// The pool that runs voice work: every job calls the online speech API, so it
/// belongs with the other network work instead of blocking the import pool on a
/// socket.
/// @param game Game services supplying state, settings and engine handles.
/// @return Borrowed result, or nullptr when none is available.
engine::core::task_pool *job_pool(const core::game &game) {
    return game.online_tasks();
}

assets::voice_online_config online_config_of(const core::game &game) {
    assets::voice_online_config config;

    config.tts_provider = game.settings().online_tts_provider;

    config.tts_key = engine::online::resolve_api_key({
        .provider = game.settings().online_tts_provider,
        .key = game.settings().online_tts_key,
    });

    config.tts_model = game.settings().online_tts_model;

    config.mt_provider = game.settings().online_mt_provider;

    config.mt_key = engine::online::resolve_api_key({
        .provider = game.settings().online_mt_provider,
        .key = game.settings().online_mt_key,
    });

    config.mt_model = game.settings().online_mt_model;

    return config;
}

std::shared_ptr<voice_job> script_voice_local::make_job(
    core::game &game, const data::script_document &script,
    std::size_t scene_index, std::size_t line_index,
    const std::shared_ptr<std::atomic<bool>> &cancelled) {
    const data::script_line &line =
        script.scenes.at(scene_index).lines.at(line_index);

    const std::string voice_name =
        data::script_voice_name(scene_index, line_index);

    auto job = std::make_shared<voice_job>();

    job->scene_index = scene_index;
    job->line_index = line_index;
    job->script_id = script.id;
    job->text = line.text;
    job->tone = line.tone;

    job->voice_rel = engine::platform::file::join({
        .directory = engine::platform::file::join(
            {.directory = "scripts", .name = script.id}),
        .name = engine::platform::file::join(
            {.directory = "voices", .name = voice_name}),
    });

    job->voice_dir_abs = engine::platform::file::join(
        {.directory = game.data()->script_dir(script), .name = "voices"});

    job->voice_abs = engine::platform::file::join(
        {.directory = job->voice_dir_abs, .name = voice_name});

    job->mt_online = game.settings().online_mt;
    job->cancelled = cancelled;
    job->online_config = online_config_of(game);

    const data::character *character = speaker_character(game, line);

    const bool speakable =
        character != nullptr && assets::voice_source_available({
                                    .provider = job->online_config.tts_provider,
                                    .sample = character->voice,
                                    .reference_id = character->fish_audio_voice,
                                });

    if (!speakable) {
        job->error = failure::Asset;
        return job;
    }

    if (!character->voice.empty()) {
        job->voice_sample = game.data()->path(character->voice);
    }

    job->reference_id = character->fish_audio_voice;

    speech_plan plan = plan_speech(*character, line.text);

    job->language = std::move(plan.language);
    job->target_language = std::move(plan.target_language);
    job->terms = std::move(plan.terms);

    return job;
}

void script_voice_local::finish_job(job_manager &state,
                                    const std::shared_ptr<voice_job> &job) {
    {
        const std::scoped_lock lock(state.mutex);
        std::erase(state.running, job);
        state.done.push_back(job);
    }

    state.finished.notify_all();
}

void script_voice_local::submit_job(core::game &game, job_manager &state,
                                    const std::shared_ptr<voice_job> &job) {
    {
        const std::scoped_lock lock(state.mutex);
        state.running.push_back(job);
    }

    engine::core::task_pool *pool = job_pool(game);

    if (pool == nullptr ||
        !pool->submit({
            .work =
                [&state, job] {
                    script_voice::script_voice_job_helpers::run_job(state,
                                                                    *job);

                    script_voice_local::finish_job(state, job);
                },
            .discard = {},
        })) {
        job->error = failure::Backend;
        script_voice_local::finish_job(state, job);
    }
}

void script_voice_local::begin_batch(job_manager &state, ui::script_state &view,
                                     std::size_t total) {
    state.cancelled = std::make_shared<std::atomic<bool>>(false);
    state.failed = 0;
    state.asset_failed = 0;
    state.status_phase = std::nullopt;
    script_voice::script_voice_job_helpers::set_phase(state, phase::Idle);
    view.voice_busy = true;
    view.voice_total = total;
    view.voice_done = 0;

    view.voice_status =
        std::string(engine::i18n::tr(engine::i18n::key::scriptVoiceBusy));
}

/// Rebuilds the stage line only when its step or count changed, since the
/// editor redraws every frame while the batch runs.
/// @param state Mutable state updated during the call.
/// @param view View state read and updated for this frame.
/// @param value Value read from the parsed structure without taking ownership.
/// @param line Zero-based line index.
/// @param total Count or index used by total.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void script_voice_local::set_stage_status(job_manager &state,
                                          ui::script_state &view, phase value,
                                          std::size_t line, std::size_t total) {
    const int step = static_cast<int>(value);

    if (state.status_phase == step && state.status_line == line &&
        state.status_total == total) {
        return;
    }

    state.status_phase = step;
    state.status_line = line;
    state.status_total = total;

    const std::string_view phase = engine::i18n::tr(phase_key(value));

    view.voice_status =
        engine::i18n::format(engine::i18n::key::scriptVoiceStepProgress, phase,
                             static_cast<unsigned long long>(line),
                             static_cast<unsigned long long>(total));
}

/// Polls the voice pool before finished results are read, because the pool is
/// what finalises a submitted worker.
/// @param game Game services supplying state, settings and engine handles.
void script_voice_local::poll_finished_pool(core::game &game) {
    engine::core::task_pool *pool = job_pool(game);

    if (pool != nullptr) {
        pool->poll();
    }
}

/// Stores a finished job's voice into its line; false when the editor moved to
/// another script, the line is gone, or the job failed.
/// @param script Script document being edited or exported.
/// @param job In-flight job whose stage and error state are advanced.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool script_voice_local::store_finished_line(data::script_document *script,
                                             const voice_job &job) {
    if (script == nullptr || script->id != job.script_id ||
        job.scene_index >= script->scenes.size()) {
        return false;
    }

    std::vector<data::script_line> &lines =
        script->scenes.at(job.scene_index).lines;

    if (job.line_index >= lines.size() || job.error != failure::None) {
        return false;
    }

    data::script_line &line = lines.at(job.line_index);

    line.voice = job.voice_rel;
    line.voice_ready = true;
    line.spoken_text = job.spoken_text;

    return true;
}

void script_voice_local::count_failure(job_manager &state,
                                       const voice_job &job) {
    if (job.error == failure::Asset) {
        ++state.asset_failed;
    } else if (job.error != failure::None) {
        ++state.failed;
    }
}

/// The line shown once the batch finished: a backend failure wins over a
/// missing asset, and a clean batch reports success.
/// @param state Read-only state consulted for this frame.
/// @return Borrowed UTF-8 text valid while the underlying state lives.
std::string_view result_status_key(const job_manager &state) {
    if (state.failed > 0) {
        return engine::i18n::key::scriptVoiceFailed;
    }

    if (state.asset_failed > 0) {
        return engine::i18n::key::scriptErrorAsset;
    }

    return engine::i18n::key::scriptVoiceGenerated;
}

/// Collects every finished job into its line and, once the last one is in,
/// replaces the per-step status with the batch's outcome.
/// @param game Game services supplying state, settings and engine handles.
/// @param state Mutable state updated during the call.
/// @param view View state read and updated for this frame.
/// @param finished Read-only std::deque<std::shared_ptr<voice_job>> borrowed
/// for the call.
/// @param running True to enable running; false to leave it off.
/// @throws std::bad_alloc when allocating state or buffers.
void script_voice_local::collect_finished(
    core::game &game, job_manager &state, ui::script_state &view,
    const std::deque<std::shared_ptr<voice_job>> &finished, bool running) {
    const std::size_t index = current_script(game);

    data::script_document *script = index < game.data()->scripts().size()
                                        ? &game.data()->scripts().at(index)
                                        : nullptr;

    bool changed = false;

    for (const std::shared_ptr<voice_job> &job : finished) {
        if (script_voice_local::store_finished_line(script, *job)) {
            changed = true;
        }

        ++view.voice_done;

        script_voice_local::count_failure(state, *job);
    }

    if (changed) {
        std::ignore = game.data()->script_save(*script);
    }

    if (running) {
        return;
    }

    view.voice_status = std::string(engine::i18n::tr(result_status_key(state)));
}
} // namespace
} // namespace manotete::game::ui::script_voice

namespace manotete::game::ui {
void ui::script_work_host::generate(
    const script_voice::script_line_target &target) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_voice;
    const std::size_t scene_index = target.scene_index;
    const std::size_t line_index = target.line_index;

    job_manager &state = script_voice_local::jobs(game);
    const std::size_t index = current_script(game);

    if (game.script_view() == nullptr || game.script_view()->voice_busy ||
        index >= game.data()->scripts().size()) {
        return;
    }

    const data::script_document &script = game.data()->scripts().at(index);

    if (scene_index >= script.scenes.size() ||
        line_index >= script.scenes.at(scene_index).lines.size()) {
        return;
    }

    script_voice_local::begin_batch(state, *game.script_view(), 1);

    script_voice_local::submit_job(
        game, state,
        script_voice_local::make_job(game, script, scene_index, line_index,
                                     state.cancelled));
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_voice {

} // namespace manotete::game::ui::script_voice

namespace manotete::game::ui {
void ui::script_work_host::generate_all() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_voice;
    job_manager &state = script_voice_local::jobs(game);
    const std::size_t index = current_script(game);

    if (game.script_view() == nullptr || game.script_view()->voice_busy ||
        index >= game.data()->scripts().size()) {
        return;
    }

    const data::script_document &script = game.data()->scripts().at(index);
    std::vector<std::pair<std::size_t, std::size_t>> pending;

    for (std::size_t scene_index = 0; scene_index < script.scenes.size();
         ++scene_index) {
        const std::vector<data::script_line> &lines =
            script.scenes.at(scene_index).lines;

        for (std::size_t line_index = 0; line_index < lines.size();
             ++line_index) {
            if (line_can_generate(game, lines.at(line_index))) {
                pending.emplace_back(scene_index, line_index);
            }
        }
    }

    if (pending.empty()) {
        return;
    }

    script_voice_local::begin_batch(state, *game.script_view(), pending.size());

    for (const auto &[scene_index, line_index] : pending) {
        script_voice_local::submit_job(
            game, state,
            script_voice_local::make_job(game, script, scene_index, line_index,
                                         state.cancelled));
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_voice {

} // namespace manotete::game::ui::script_voice

namespace manotete::game::ui {
void ui::script_work_host::remove(
    const script_voice::script_line_target &target) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_voice;
    const std::size_t scene_index = target.scene_index;
    const std::size_t line_index = target.line_index;

    const std::size_t index = current_script(game);

    if (index >= game.data()->scripts().size()) {
        return;
    }

    data::script_document &script = game.data()->scripts().at(index);

    if (scene_index >= script.scenes.size() ||
        line_index >= script.scenes.at(scene_index).lines.size()) {
        return;
    }

    data::script_line &line =
        script.scenes.at(scene_index).lines.at(line_index);

    const std::string voice = line.voice;

    line.voice.clear();
    line.voice_ready = false;
    line.spoken_text.clear();
    std::ignore = game.data()->script_save(script);

    if (!voice.empty()) {
        // Quiet: a second window auditioning this very voice has the file open
        // on purpose, and the script already dropped its reference.
        engine::platform::file::file_io::remove_quiet(game.data()->path(voice));
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_voice {

} // namespace manotete::game::ui::script_voice

namespace manotete::game::ui {
void ui::script_work_host::script_voice_update() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_voice;
    job_manager *state_ptr = script_voice_local::find_jobs(game);

    if (state_ptr == nullptr) {
        return;
    }

    job_manager &state = *state_ptr;
    std::deque<std::shared_ptr<voice_job>> finished;
    bool running = false;

    {
        const std::scoped_lock lock(state.mutex);
        finished.swap(state.done);
        running = !state.running.empty();
    }

    script_voice_local::poll_finished_pool(game);

    if (game.script_view() == nullptr) {
        return;
    }

    ui::script_state &view = *game.script_view();

    if (!finished.empty()) {
        script_voice_local::collect_finished(game, state, view, finished,
                                             running);
    }

    view.voice_busy = running;

    if (running) {
        script_voice_local::set_stage_status(
            state, view,
            static_cast<phase>(state.phase.load(std::memory_order_relaxed)),
            std::min(view.voice_done + 1, view.voice_total), view.voice_total);
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_voice {

} // namespace manotete::game::ui::script_voice

namespace manotete::game::ui {
void ui::script_work_host::cancel() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_voice;
    job_manager *state_ptr = script_voice_local::find_jobs(game);

    if (state_ptr == nullptr) {
        return;
    }

    job_manager &state = *state_ptr;

    {
        std::unique_lock<std::mutex> lock(state.mutex);

        if (state.cancelled != nullptr) {
            state.cancelled->store(true);

            state.finished.wait(lock,
                                [&state] { return state.running.empty(); });

            state.done.clear();
            state.cancelled.reset();
            state.status_phase = std::nullopt;
        }
    }

    // The pool must finish what it still holds before the sessions drop, so a
    // worker never reaches a client or a model the editor already released.
    engine::core::task_pool *pool = job_pool(game);

    while (pool != nullptr && pool->poll()) {
    }

    {
        const std::scoped_lock lock(state.backend_mutex);
        state.local_bridge.reset();
    }

    if (game.script_view() != nullptr) {
        ui::script_state &view = *game.script_view();
        view.voice_busy = false;
        view.voice_total = 0;
        view.voice_done = 0;
        view.voice_status.clear();
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_voice {
} // namespace manotete::game::ui::script_voice
