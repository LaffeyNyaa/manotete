#ifndef MANO_GAME_UI_SCRIPT_VOICE_WORKER_H
#define MANO_GAME_UI_SCRIPT_VOICE_WORKER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/ui/script_voice_job.h"

/// Records `value` on `job` and returns false so a stage can return it
/// directly.
bool mano_script_voice_worker_fail(mano_script_voice_job_t *job,
                                   mano_script_voice_failure_t value);

/// Normalizes `pcm` and writes it as an OGG next to its script via a staging
/// file.
bool mano_script_voice_worker_encode_speech(mano_script_voice_job_t *job,
                                            const int16_t *pcm,
                                            size_t sample_count,
                                            int sample_rate);

/// Opens or reuses the batch's local translation bridge when needed.
bool mano_script_voice_worker_prepare_local_bridge(
    mano_script_voice_job_manager_t *manager, mano_script_voice_job_t *job);

/// Translates `job->text` into `speech`; reports the job's failure on refusal.
bool mano_script_voice_worker_translate_speech(
    mano_script_voice_job_manager_t *manager, mano_script_voice_job_t *job,
    char **speech);

/// Clones the voice sample and streams the speech back into `pcm`.
bool mano_script_voice_worker_synthesize_online(
    mano_script_voice_job_manager_t *manager, mano_script_voice_job_t *job,
    const char *speech, int16_t **pcm, size_t *sample_count, int *sample_rate);

#endif // MANO_GAME_UI_SCRIPT_VOICE_WORKER_H
