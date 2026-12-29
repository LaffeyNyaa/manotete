#include "manotete/game/ui/script_voice_job.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/assets/online_voice.h"

void mano_script_voice_job_destroy(mano_script_voice_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->script_id);
    free(job->text);
    free(job->voice_sample);
    free(job->reference_id);
    free(job->language);
    free(job->target_language);
    free(job->terms);
    free(job->terms_storage);
    free(job->voice_rel);
    free(job->voice_abs);
    free(job->voice_dir_abs);
    free(job->spoken_text);
    free(job->online_config.tts_provider);
    free(job->online_config.tts_key);
    free(job->online_config.tts_model);
    free(job->online_config.mt_provider);
    free(job->online_config.mt_key);
    free(job->online_config.mt_model);
    free(job);
}

void mano_script_voice_job_manager_init(
    mano_script_voice_job_manager_t *manager) {
    memset(manager, 0, sizeof(*manager));
    atomic_init(&manager->cancelled, false);
    atomic_init(&manager->phase, MANO_SCRIPT_VOICE_PHASE_IDLE);
}

void mano_script_voice_job_manager_destroy(
    mano_script_voice_job_manager_t *manager) {
    if (manager == NULL) {
        return;
    }

    for (size_t i = 0; i < manager->running_count; ++i) {
        mano_script_voice_job_destroy(manager->running[i]);
    }

    for (size_t i = 0; i < manager->done_count; ++i) {
        mano_script_voice_job_destroy(manager->done[i]);
    }

    free(manager->running);
    free(manager->done);
    mano_bridge_destroy(manager->local_bridge);
    mano_dashscope_client_destroy(manager->online_client);
    mano_asset_voice_id_map_destroy(&manager->online_voices);
    memset(manager, 0, sizeof(*manager));
}
