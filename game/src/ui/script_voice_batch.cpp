#include "manotete/game/ui/script_voice_batch.h"

#include <atomic>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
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
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/script_voice_eligibility.h"
#include "manotete/game/ui/script_voice_job.h"
#include "manotete/game/ui/script_voice_plan.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
using script_voice::failure;
using script_voice::job_manager;
using script_voice::phase;
using script_voice::speech_plan;
using script_voice::voice_job;

namespace {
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
} // namespace

job_manager *script_voice_batch::find(core::game &game) {
    return game.script_voice_jobs().get();
}

job_manager &script_voice_batch::state(core::game &game) {
    if (game.script_voice_jobs() == nullptr) {
        game.set_script_voice_jobs(std::make_shared<job_manager>());
    }

    return *game.script_voice_jobs();
}

engine::core::task_pool *script_voice_batch::pool(const core::game &game) {
    return game.online_tasks();
}

std::shared_ptr<voice_job> script_voice_batch::make_job(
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

    const data::character *character =
        script_voice::speaker_character(game, line);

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

    speech_plan plan = script_voice::plan_speech(*character, line.text);

    job->language = std::move(plan.language);
    job->target_language = std::move(plan.target_language);
    job->terms = std::move(plan.terms);

    return job;
}

void script_voice_batch::finish(job_manager &state,
                                const std::shared_ptr<voice_job> &job) {
    {
        const std::scoped_lock lock(state.mutex);
        std::erase(state.running, job);
        state.done.push_back(job);
    }

    state.finished.notify_all();
}

void script_voice_batch::submit(core::game &game, job_manager &state,
                                const std::shared_ptr<voice_job> &job) {
    {
        const std::scoped_lock lock(state.mutex);
        state.running.push_back(job);
    }

    engine::core::task_pool *pool = script_voice_batch::pool(game);

    if (pool == nullptr ||
        !pool->submit({
            .work =
                [&state, job] {
                    script_voice::script_voice_job_helpers::run_job(state,
                                                                    *job);

                    script_voice_batch::finish(state, job);
                },
            .discard = {},
        })) {
        job->error = failure::Backend;
        script_voice_batch::finish(state, job);
    }
}

void script_voice_batch::begin(job_manager &state, script_state &view,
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

void script_voice_batch::set_stage_status(job_manager &state,
                                          script_state &view, phase value,
                                          std::size_t line, std::size_t total) {
    const int step = static_cast<int>(value);

    if (state.status_phase == step && state.status_line == line &&
        state.status_total == total) {
        return;
    }

    state.status_phase = step;
    state.status_line = line;
    state.status_total = total;

    const std::string_view phase_name = engine::i18n::tr(phase_key(value));

    view.voice_status =
        engine::i18n::format(engine::i18n::key::scriptVoiceStepProgress,
                             phase_name, static_cast<unsigned long long>(line),
                             static_cast<unsigned long long>(total));
}

void script_voice_batch::poll_pool(core::game &game) {
    engine::core::task_pool *pool = script_voice_batch::pool(game);

    if (pool != nullptr) {
        pool->poll();
    }
}

bool script_voice_batch::store_finished_line(data::script_document *script,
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

void script_voice_batch::count_failure(job_manager &state,
                                       const voice_job &job) {
    if (job.error == failure::Asset) {
        ++state.asset_failed;
    } else if (job.error != failure::None) {
        ++state.failed;
    }
}

void script_voice_batch::collect_finished(
    core::game &game, job_manager &state, script_state &view,
    const std::deque<std::shared_ptr<voice_job>> &finished, bool running) {
    const std::size_t index = script_voice::current_script(game);

    data::script_document *script = index < game.data()->scripts().size()
                                        ? &game.data()->scripts().at(index)
                                        : nullptr;

    bool changed = false;

    for (const std::shared_ptr<voice_job> &job : finished) {
        if (script_voice_batch::store_finished_line(script, *job)) {
            changed = true;
        }

        ++view.voice_done;

        script_voice_batch::count_failure(state, *job);
    }

    if (changed) {
        std::ignore = game.data()->script_save(*script);
    }

    if (running) {
        return;
    }

    view.voice_status = std::string(engine::i18n::tr(result_status_key(state)));
}
} // namespace manotete::game::ui::detail
