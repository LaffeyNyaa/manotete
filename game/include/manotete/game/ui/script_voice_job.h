#ifndef MANO_GAME_UI_SCRIPT_VOICE_JOB_H
#define MANO_GAME_UI_SCRIPT_VOICE_JOB_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/inference/bridge_types.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/ui/script_voice_job_types.h"

/// Releases `job` and every block it owns; NULL is a no-op.
void mano_script_voice_job_destroy(mano_script_voice_job_t *job);

/// Initializes `manager`; call `mano_script_voice_job_manager_destroy` to
/// release.
void mano_script_voice_job_manager_init(
    mano_script_voice_job_manager_t *manager);

/// Releases every job and session owned by `manager`.
void mano_script_voice_job_manager_destroy(
    mano_script_voice_job_manager_t *manager);

/// @return The localized key of the stage `value` displays.
const char *mano_script_voice_phase_key(mano_script_voice_phase_t value);

/// Records the worker's stage for the editor status line.
void mano_script_voice_set_phase(mano_script_voice_job_manager_t *manager,
                                 mano_script_voice_phase_t value);

/// Runs one synthesis entirely on a worker; never touches shared game data.
void mano_script_voice_run_job(mano_script_voice_job_manager_t *manager,
                               mano_script_voice_job_t *job);

#endif // MANO_GAME_UI_SCRIPT_VOICE_JOB_H
