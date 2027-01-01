#ifndef MANO_GAME_UI_SCRIPT_VOICE_BATCH_H
#define MANO_GAME_UI_SCRIPT_VOICE_BATCH_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/game/ui/script_voice.h"
#include "manotete/game/ui/script_voice_job.h"

typedef struct mano_script_state mano_script_state_t;
typedef struct mano_script_work_host mano_script_work_host_t;

/// @return The batch state the game holds, or NULL when no batch ever ran.
mano_script_voice_job_manager_t *
mano_script_voice_batch_find(const mano_game_t *game);

/// @return The batch state the game holds, created on first use.
mano_script_voice_job_manager_t *
mano_script_voice_batch_state(const mano_game_t *game);

/// @return The pool that runs voice work, or NULL when none is available.
mano_task_pool_t *mano_script_voice_batch_pool(const mano_game_t *game);

/// Captures one line as a job, resolving its voice paths and its speaker's
/// plan.
mano_script_voice_job_t *mano_script_voice_batch_make_job(
    const mano_game_t *game, const mano_script_document_t *script,
    size_t scene_index, size_t line_index, atomic_bool *cancelled);

/// Submits one job to the online pool, or fails it when the pool refuses.
void mano_script_voice_batch_submit(const mano_game_t *game,
                                    mano_script_voice_job_manager_t *manager,
                                    mano_script_voice_job_t *job);

/// Polls the voice pool before finished results are read.
void mano_script_voice_batch_poll_pool(const mano_game_t *game);

/// Collects every finished job into its line and replaces the status at the
/// end.
void mano_script_voice_batch_collect_finished(
    const mano_game_t *game, mano_script_voice_job_manager_t *manager,
    const mano_script_state_t *view, bool running);

/// Starts a batch of `total` lines, resetting the counters and the status.
void mano_script_voice_batch_begin(mano_script_voice_job_manager_t *manager,
                                   const mano_script_state_t *view,
                                   size_t total);

/// Rebuilds the stage line only when its step, line or count changed.
void mano_script_voice_batch_set_stage_status(
    mano_script_voice_job_manager_t *manager, const mano_script_state_t *view,
    mano_script_voice_phase_t value, size_t line, size_t total);

/// Generates the voice of one line, or every generatable line.
void mano_script_voice_batch_generate(const mano_game_t *game,
                                      mano_script_voice_line_target_t target);

void mano_script_voice_batch_generate_all(const mano_game_t *game);

/// Removes the stored voice file of one line.
void mano_script_voice_batch_remove(const mano_game_t *game,
                                    mano_script_voice_line_target_t target);

/// Polls finished jobs and updates the editor status.
void mano_script_voice_batch_update(const mano_game_t *game);

/// Cancels the active batch and waits for the pool to finish running work.
void mano_script_voice_batch_cancel(const mano_game_t *game);

#endif // MANO_GAME_UI_SCRIPT_VOICE_BATCH_H
