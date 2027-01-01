#include "manotete/game/ui/script_voice_batch.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/settings.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/store.h"
#include "manotete/game/data/text.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_voice_rules.h"
#include "manotete/game/ui/script_work_host.h"

typedef struct mano_script_voice_pool_context {
    mano_script_voice_job_manager_t *manager;
    mano_script_voice_job_t *job;
} mano_script_voice_pool_context_t;

static char *mano_script_voice_batch_copy(const char *text) {
    if (text == NULL || text[0] == '\0') {
        return NULL;
    }

    return mano_script_strdup(text, strlen(text));
}

static void
mano_script_voice_batch_online_config(const mano_game_t *game,
                                      mano_asset_voice_online_config_t *out) {
    const mano_settings_t *settings = mano_game_settings_const(game);

    const mano_text_result_t tts_key =
        mano_resolve_api_key((mano_api_key_source_t){
            settings->online_tts_provider,
            settings->online_tts_provider != NULL
                ? strlen(settings->online_tts_provider)
                : 0,
            settings->online_tts_key,
            settings->online_tts_key != NULL ? strlen(settings->online_tts_key)
                                             : 0});

    const mano_text_result_t mt_key = mano_resolve_api_key((
        mano_api_key_source_t){
        settings->online_mt_provider,
        settings->online_mt_provider != NULL
            ? strlen(settings->online_mt_provider)
            : 0,
        settings->online_mt_key,
        settings->online_mt_key != NULL ? strlen(settings->online_mt_key) : 0});

    out->tts_provider =
        mano_script_voice_batch_copy(settings->online_tts_provider);

    out->tts_key = tts_key.status == MANO_OK ? tts_key.text : NULL;
    out->tts_model = mano_script_voice_batch_copy(settings->online_tts_model);

    out->mt_provider =
        mano_script_voice_batch_copy(settings->online_mt_provider);

    out->mt_key = mt_key.status == MANO_OK ? mt_key.text : NULL;
    out->mt_model = mano_script_voice_batch_copy(settings->online_mt_model);

    if (tts_key.status != MANO_OK) {
        free(tts_key.text);
    }

    if (mt_key.status != MANO_OK) {
        free(mt_key.text);
    }
}

static void
mano_script_voice_batch_copy_terms(const mano_script_voice_speech_plan_t *plan,
                                   mano_script_voice_job_t *job) {
    if (plan->term_count == 0) {
        return;
    }

    size_t total = 0;

    for (size_t i = 0; i < plan->term_count; ++i) {
        total += plan->terms[i].source_size + 1U;
        total += plan->terms[i].target_size + 1U;
    }

    char *storage = calloc(total, 1U);
    mano_glossary_term_t *terms = calloc(plan->term_count, sizeof(*terms));

    if (storage == NULL || terms == NULL) {
        free(storage);
        free(terms);
        return;
    }

    char *cursor = storage;

    for (size_t i = 0; i < plan->term_count; ++i) {
        const size_t source_size = plan->terms[i].source_size;
        const size_t target_size = plan->terms[i].target_size;
        memcpy(cursor, plan->terms[i].source, source_size);
        terms[i].source = cursor;
        terms[i].source_size = source_size;
        cursor += source_size + 1U;
        memcpy(cursor, plan->terms[i].target, target_size);
        terms[i].target = cursor;
        terms[i].target_size = target_size;
        cursor += target_size + 1U;
    }

    job->terms_storage = storage;
    job->terms = terms;
    job->term_count = plan->term_count;
}

mano_script_voice_job_manager_t *
mano_script_voice_batch_find(const mano_game_t *game) {
    return mano_script_work_host_find_voice_jobs(
        mano_game_script_work_ui(game));
}

mano_script_voice_job_manager_t *
mano_script_voice_batch_state(const mano_game_t *game) {
    return mano_script_work_host_voice_jobs(mano_game_script_work_ui(game));
}

mano_task_pool_t *mano_script_voice_batch_pool(const mano_game_t *game) {
    return mano_game_online_tasks(game);
}

mano_script_voice_job_t *mano_script_voice_batch_make_job(
    const mano_game_t *game, const mano_script_document_t *script,
    size_t scene_index, size_t line_index, atomic_bool *cancelled) {
    if (script == NULL || scene_index >= script->scenes.count ||
        line_index >= script->scenes.items[scene_index].lines.count) {
        return NULL;
    }

    const mano_script_line_t *line =
        script->scenes.items[scene_index].lines.items + line_index;

    const mano_text_result_t voice_name =
        mano_script_voice_name(scene_index, line_index);

    const mano_text_result_t script_dir =
        mano_store_script_dir(mano_game_data(game), script);

    const mano_text_result_t scripts_dir = mano_file_join(
        "scripts", 7, script->id, script->id != NULL ? strlen(script->id) : 0);

    const mano_text_result_t script_rel_dir = mano_file_join(
        scripts_dir.text,
        scripts_dir.status == MANO_OK ? strlen(scripts_dir.text) : 0, "voices",
        6);

    const mano_text_result_t voices_abs = mano_file_join(
        script_dir.text,
        script_dir.status == MANO_OK ? strlen(script_dir.text) : 0, "voices",
        6);

    mano_script_voice_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL || voice_name.status != MANO_OK ||
        script_dir.status != MANO_OK || script_dir.text == NULL ||
        scripts_dir.status != MANO_OK || script_rel_dir.status != MANO_OK ||
        voices_abs.status != MANO_OK || voices_abs.text == NULL) {
        free(voice_name.text);
        free(script_dir.text);
        free(scripts_dir.text);
        free(script_rel_dir.text);
        free(voices_abs.text);
        mano_script_voice_job_destroy(job);
        return NULL;
    }

    job->scene_index = scene_index;
    job->line_index = line_index;
    job->script_id = mano_script_voice_batch_copy(script->id);
    job->text = mano_script_voice_batch_copy(line->text);
    job->tone = line->tone;
    job->cancelled = cancelled;

    job->voice_rel =
        mano_file_join(script_rel_dir.text, strlen(script_rel_dir.text),
                       voice_name.text, strlen(voice_name.text))
            .text;

    job->voice_dir_abs = voices_abs.text;

    job->voice_abs = mano_file_join(voices_abs.text, strlen(voices_abs.text),
                                    voice_name.text, strlen(voice_name.text))
                         .text;

    mano_script_voice_batch_online_config(game, &job->online_config);
    job->mt_online = mano_game_settings_const(game)->online_mt;

    free(voice_name.text);
    free(scripts_dir.text);
    free(script_rel_dir.text);

    const mano_character_t *character =
        mano_script_voice_speaker_character(game, line);

    const bool speakable =
        character != NULL &&
        mano_asset_voice_source_available((mano_asset_voice_source_t){
            job->online_config.tts_provider,
            job->online_config.tts_provider != NULL
                ? strlen(job->online_config.tts_provider)
                : 0,
            character->voice,
            character->voice != NULL ? strlen(character->voice) : 0,
            character->fish_audio_voice,
            character->fish_audio_voice != NULL
                ? strlen(character->fish_audio_voice)
                : 0,
        });

    if (!speakable) {
        job->error = MANO_SCRIPT_VOICE_FAILURE_ASSET;
        return job;
    }

    if (character->voice != NULL && character->voice[0] != '\0') {
        const mano_text_result_t sample = mano_store_path(
            mano_game_data(game), character->voice, strlen(character->voice));

        if (sample.status == MANO_OK) {
            job->voice_sample = sample.text;
        }
    }

    job->reference_id =
        mano_script_voice_batch_copy(character->fish_audio_voice);

    mano_script_voice_speech_plan_t plan = {0};

    if (mano_script_voice_plan_speech(
            character, line->text, line->text != NULL ? strlen(line->text) : 0,
            &plan) == MANO_OK) {
        job->language = plan.language;
        job->target_language = plan.target_language;
        mano_script_voice_batch_copy_terms(&plan, job);
        plan.language = NULL;
        plan.target_language = NULL;
        memset(&plan, 0, sizeof(plan));
    }

    mano_script_voice_speech_plan_destroy(&plan);
    return job;
}

static void mano_script_voice_pool_run(void *context) {
    mano_script_voice_pool_context_t *pool = context;
    mano_script_voice_run_job(pool->manager, pool->job);
}

static void mano_script_voice_pool_discard(void *context) { free(context); }

static void
mano_script_voice_batch_finish(mano_script_voice_job_manager_t *manager,
                               const mano_script_voice_job_t *job) {
    for (size_t i = 0; i < manager->running_count; ++i) {
        if (manager->running[i] == job) {
            manager->running[i] = manager->running[manager->running_count - 1U];
            --manager->running_count;
            break;
        }
    }

    if (manager->done_count == manager->done_capacity) {
        const size_t capacity =
            manager->done_capacity == 0U ? 8U : manager->done_capacity * 2U;

        mano_script_voice_job_t **items =
            realloc(manager->done, capacity * sizeof(*items));

        if (items == NULL) {
            mano_script_voice_job_destroy(job);
            return;
        }

        manager->done = items;
        manager->done_capacity = capacity;
    }

    manager->done[manager->done_count++] = job;
}

void mano_script_voice_batch_submit(const mano_game_t *game,
                                    mano_script_voice_job_manager_t *manager,
                                    mano_script_voice_job_t *job) {
    if (manager == NULL || job == NULL) {
        return;
    }

    if (manager->running_count == manager->running_capacity) {
        const size_t capacity = manager->running_capacity == 0U
                                    ? 8U
                                    : manager->running_capacity * 2U;

        mano_script_voice_job_t **items =
            realloc(manager->running, capacity * sizeof(*items));

        if (items == NULL) {
            job->error = MANO_SCRIPT_VOICE_FAILURE_BACKEND;
            job->done = true;
            mano_script_voice_batch_finish(manager, job);
            return;
        }

        manager->running = items;
        manager->running_capacity = capacity;
    }

    manager->running[manager->running_count++] = job;

    mano_script_voice_pool_context_t *context = malloc(sizeof(*context));
    mano_task_pool_t *pool = mano_script_voice_batch_pool(game);

    if (context != NULL) {
        context->manager = manager;
        context->job = job;
    }

    if (context == NULL || pool == NULL ||
        mano_task_pool_submit(
            pool, (mano_task_pool_job_t){mano_script_voice_pool_run, context},
            (mano_task_pool_job_t){mano_script_voice_pool_discard, context}) !=
            MANO_OK) {
        free(context);
        job->error = MANO_SCRIPT_VOICE_FAILURE_BACKEND;
        job->done = true;
        mano_script_voice_batch_finish(manager, job);
    }
}

void mano_script_voice_batch_poll_pool(const mano_game_t *game) {
    mano_task_pool_t *pool = mano_script_voice_batch_pool(game);

    if (pool != NULL) {
        (void)mano_task_pool_poll(pool);
    }
}

void mano_script_voice_batch_begin(mano_script_voice_job_manager_t *manager,
                                   const mano_script_state_t *view,
                                   size_t total) {
    atomic_store(&manager->cancelled, false);
    manager->failed = 0;
    manager->asset_failed = 0;
    manager->has_status_phase = false;
    mano_script_voice_set_phase(manager, MANO_SCRIPT_VOICE_PHASE_IDLE);
    mano_script_state_set_voice_busy(view, true);
    mano_script_state_set_voice_total(view, total);
    mano_script_state_set_voice_done(view, 0);

    const char *busy =
        mano_locale_tr(mano_locale_instance(), "scriptVoiceBusy", 15);

    mano_script_state_set_voice_status(view, busy, strlen(busy));
}

void mano_script_voice_batch_set_stage_status(
    mano_script_voice_job_manager_t *manager, const mano_script_state_t *view,
    mano_script_voice_phase_t value, size_t line, size_t total) {
    const int step = (int)value;

    if (manager->has_status_phase && manager->status_phase == step &&
        manager->status_line == line && manager->status_total == total) {
        return;
    }

    manager->has_status_phase = true;
    manager->status_phase = step;
    manager->status_line = line;
    manager->status_total = total;

    const char *phase_name = mano_locale_tr(
        mano_locale_instance(), mano_script_voice_phase_key(value),
        strlen(mano_script_voice_phase_key(value)));

    const mano_text_result_t status = mano_locale_format(
        mano_locale_instance(), "scriptVoiceStepProgress", phase_name,
        (unsigned long long)line, (unsigned long long)total);

    if (status.status == MANO_OK) {
        mano_script_state_set_voice_status(view, status.text,
                                           strlen(status.text));

        free(status.text);
    }
}

static bool mano_script_voice_batch_store_finished_line(
    const mano_script_document_t *script, const mano_script_voice_job_t *job) {
    if (script == NULL || script->id == NULL || job->script_id == NULL ||
        strcmp(script->id, job->script_id) != 0 ||
        job->scene_index >= script->scenes.count ||
        job->error != MANO_SCRIPT_VOICE_FAILURE_NONE) {
        return false;
    }

    mano_script_scene_entry_t *scene = script->scenes.items + job->scene_index;

    if (job->line_index >= scene->lines.count) {
        return false;
    }

    mano_script_line_t *line = scene->lines.items + job->line_index;

    const bool ok = job->voice_rel != NULL && job->spoken_text != NULL &&
                    mano_text_assign(&line->voice, job->voice_rel,
                                     strlen(job->voice_rel)) == MANO_OK &&
                    mano_text_assign(&line->spoken_text, job->spoken_text,
                                     strlen(job->spoken_text)) == MANO_OK;

    line->voice_ready = ok;
    return ok;
}

void mano_script_voice_batch_collect_finished(
    const mano_game_t *game, mano_script_voice_job_manager_t *manager,
    const mano_script_state_t *view, bool running) {
    const size_t index = mano_script_voice_current_script(game);

    const mano_script_list_t *scripts =
        mano_store_scripts(mano_game_data(game));

    mano_script_document_t *script =
        scripts != NULL && index < scripts->count
            ? mano_store_script_at(mano_game_data(game), index)
            : NULL;

    bool changed = false;

    for (size_t i = 0; i < manager->done_count; ++i) {
        mano_script_voice_job_t *job = manager->done[i];

        if (mano_script_voice_batch_store_finished_line(script, job)) {
            changed = true;
        }

        mano_script_state_set_voice_done(
            view, mano_script_state_voice_done(view) + 1);

        if (job->error == MANO_SCRIPT_VOICE_FAILURE_ASSET) {
            ++manager->asset_failed;
        } else if (job->error != MANO_SCRIPT_VOICE_FAILURE_NONE) {
            ++manager->failed;
        }

        mano_script_voice_job_destroy(job);
    }

    manager->done_count = 0;

    if (changed) {
        (void)mano_store_script_save(mano_game_data(game), index);
    }

    if (!running) {
        const char *key = manager->failed > 0 ? "scriptVoiceFailed"
                                              : (manager->asset_failed > 0
                                                     ? "scriptErrorAsset"
                                                     : "scriptVoiceGenerated");

        const char *status =
            mano_locale_tr(mano_locale_instance(), key, strlen(key));

        mano_script_state_set_voice_status(view, status, strlen(status));
    }
}

void mano_script_voice_batch_generate(const mano_game_t *game,
                                      mano_script_voice_line_target_t target) {
    mano_script_voice_job_manager_t *manager =
        mano_script_voice_batch_state(game);

    mano_script_state_t *view = mano_game_script_view(game);
    const size_t index = mano_script_voice_current_script(game);

    if (manager == NULL || view == NULL || mano_script_state_voice_busy(view) ||
        index >= mano_store_scripts(mano_game_data(game))->count) {
        return;
    }

    const mano_script_document_t *script =
        mano_store_script_const_at(mano_game_data(game), index);

    if (script == NULL || !mano_script_voice_generatable(game, target)) {
        return;
    }

    mano_script_voice_batch_begin(manager, view, 1);

    mano_script_voice_job_t *job = mano_script_voice_batch_make_job(
        game, script, target.scene_index, target.line_index,
        &manager->cancelled);

    if (job != NULL) {
        mano_script_voice_batch_submit(game, manager, job);
    }
}

void mano_script_voice_batch_generate_all(const mano_game_t *game) {
    mano_script_voice_job_manager_t *manager =
        mano_script_voice_batch_state(game);

    mano_script_state_t *view = mano_game_script_view(game);
    const size_t index = mano_script_voice_current_script(game);

    if (manager == NULL || view == NULL || mano_script_state_voice_busy(view) ||
        index >= mano_store_scripts(mano_game_data(game))->count) {
        return;
    }

    const mano_script_document_t *script =
        mano_store_script_const_at(mano_game_data(game), index);

    if (script == NULL) {
        return;
    }

    size_t total = 0;

    for (size_t i = 0; i < script->scenes.count; ++i) {
        const mano_script_scene_entry_t *scene = script->scenes.items + i;

        for (size_t j = 0; j < scene->lines.count; ++j) {
            if (mano_script_voice_line_can_generate(game,
                                                    scene->lines.items + j)) {
                ++total;
            }
        }
    }

    if (total == 0) {
        return;
    }

    mano_script_voice_batch_begin(manager, view, total);

    for (size_t i = 0; i < script->scenes.count; ++i) {
        const mano_script_scene_entry_t *scene = script->scenes.items + i;

        for (size_t j = 0; j < scene->lines.count; ++j) {
            if (!mano_script_voice_line_can_generate(game,
                                                     scene->lines.items + j)) {
                continue;
            }

            mano_script_voice_job_t *job = mano_script_voice_batch_make_job(
                game, script, i, j, &manager->cancelled);

            if (job != NULL) {
                mano_script_voice_batch_submit(game, manager, job);
            }
        }
    }
}

void mano_script_voice_batch_remove(const mano_game_t *game,
                                    mano_script_voice_line_target_t target) {
    const size_t index = mano_script_voice_current_script(game);

    const mano_script_list_t *scripts =
        mano_store_scripts(mano_game_data(game));

    if (scripts == NULL || index >= scripts->count) {
        return;
    }

    mano_script_document_t *script =
        mano_store_script_at(mano_game_data(game), index);

    if (script == NULL || target.scene_index >= script->scenes.count) {
        return;
    }

    mano_script_scene_entry_t *scene =
        script->scenes.items + target.scene_index;

    if (target.line_index >= scene->lines.count) {
        return;
    }

    mano_script_line_t *line = scene->lines.items + target.line_index;
    char *voice = line->voice;
    line->voice = NULL;
    line->voice_ready = false;
    (void)mano_text_assign(&line->spoken_text, "", 0);
    (void)mano_store_script_save(mano_game_data(game), index);

    if (voice != NULL) {
        const mano_text_result_t path =
            mano_store_path(mano_game_data(game), voice, strlen(voice));

        if (path.status == MANO_OK && path.text != NULL) {
            (void)mano_file_io_remove_quiet(path.text, strlen(path.text));
        }

        free(path.text);
    }

    free(voice);
}

void mano_script_voice_batch_update(const mano_game_t *game) {
    mano_script_voice_job_manager_t *manager =
        mano_script_voice_batch_find(game);

    if (manager == NULL) {
        return;
    }

    mano_script_voice_batch_poll_pool(game);
    mano_script_state_t *view = mano_game_script_view(game);

    if (view == NULL) {
        return;
    }

    const bool running = manager->running_count > 0;

    if (manager->done_count > 0) {
        mano_script_voice_batch_collect_finished(game, manager, view, running);
    }

    mano_script_state_set_voice_busy(view, running);

    if (running) {
        const size_t done = mano_script_state_voice_done(view);
        const size_t total = mano_script_state_voice_total(view);

        mano_script_voice_batch_set_stage_status(
            manager, view,
            (mano_script_voice_phase_t)atomic_load(&manager->phase),
            done < total ? done + 1U : total, total);
    }
}

void mano_script_voice_batch_cancel(const mano_game_t *game) {
    mano_script_voice_job_manager_t *manager =
        mano_script_voice_batch_find(game);

    if (manager == NULL) {
        return;
    }

    atomic_store(&manager->cancelled, true);
    mano_task_pool_t *pool = mano_script_voice_batch_pool(game);

    while (pool != NULL && mano_task_pool_pending(pool) > 0) {
        (void)mano_task_pool_poll(pool);
    }

    for (size_t i = 0; i < manager->running_count; ++i) {
        mano_script_voice_job_destroy(manager->running[i]);
    }

    for (size_t i = 0; i < manager->done_count; ++i) {
        mano_script_voice_job_destroy(manager->done[i]);
    }

    manager->running_count = 0;
    manager->done_count = 0;
    mano_bridge_destroy(manager->local_bridge);
    manager->local_bridge = NULL;
    atomic_store(&manager->cancelled, false);
    manager->has_status_phase = false;

    mano_script_state_t *view = mano_game_script_view(game);

    if (view != NULL) {
        mano_script_state_set_voice_busy(view, false);
        mano_script_state_set_voice_total(view, 0);
        mano_script_state_set_voice_done(view, 0);
        mano_script_state_set_voice_status(view, "", 0);
    }
}
