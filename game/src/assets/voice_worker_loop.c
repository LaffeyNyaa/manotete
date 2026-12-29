#include "manotete/game/assets/voice_worker_loop.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/game/assets/voice_pipeline.h"

typedef struct worker_unit {
    bool stop;
    bool prepare;
    mano_asset_voice_request_t request;
    char *speaker_path;
    mano_bridge_t *model;
} worker_unit_t;

static bool runtime_cancelled(void *user) {
    return mano_asset_voice_runtime_is_cancelled(user);
}

bool mano_asset_voice_worker_loop_holds(
    const mano_asset_voice_runtime_t *runtime, const char *path,
    size_t path_size) {
    if (runtime == NULL) {
        return false;
    }

    mano_asset_voice_runtime_lock((mano_asset_voice_runtime_t *)runtime);

    const bool found =
        mano_asset_voice_runtime_settled_has(runtime, path, path_size);

    mano_asset_voice_runtime_unlock((mano_asset_voice_runtime_t *)runtime);
    return found;
}

void mano_asset_voice_worker_loop_run_loader(
    mano_asset_voice_runtime_t *runtime) {
    mano_asset_voice_runtime_lock(runtime);

    mano_asset_voice_runtime_set_phase(runtime,
                                       MANO_ASSET_VOICE_PHASE_TRANSLATION);

    mano_asset_voice_runtime_unlock(runtime);

    const mano_bridge_result_t loaded =
        mano_bridge_translation_only(runtime_cancelled, runtime);

    mano_bridge_t *model = loaded.status == MANO_OK ? loaded.bridge : NULL;

    if (model == NULL && !mano_asset_voice_runtime_is_cancelled(runtime)) {
        mano_log_message(MANO_LOG_LEVEL_WARNING,
                         "logTranslationModelUnavailable");
    }

    mano_asset_voice_runtime_lock(runtime);
    mano_asset_voice_runtime_set_local_loading(runtime, false);

    if (!mano_asset_voice_runtime_stopping(runtime)) {
        mano_asset_voice_runtime_set_inference(runtime, model);
        model = NULL;

        const bool ready = mano_bridge_translation_ready(
            mano_asset_voice_runtime_inference(runtime));

        mano_asset_voice_runtime_set_state(
            runtime, ready ? MANO_ASSET_VOICE_STATE_READY
                           : MANO_ASSET_VOICE_STATE_FAILED);

        if (ready) {
            mano_log_message(MANO_LOG_LEVEL_INFO, "logTranslationModelLoaded");
        }
    }

    mano_asset_voice_runtime_notify_all(runtime);
    mano_asset_voice_runtime_unlock(runtime);
    mano_bridge_destroy(model);
}

static worker_unit_t take_unit(mano_asset_voice_runtime_t *runtime,
                               bool needs_local) {
    worker_unit_t unit = {0};

    mano_asset_voice_runtime_lock(runtime);

    for (;;) {
        const bool has_work =
            mano_asset_voice_runtime_request_count(runtime) > 0U ||
            mano_asset_voice_runtime_prepare_count(runtime) > 0U;

        const bool ready = mano_asset_voice_runtime_state(runtime) ==
                           MANO_ASSET_VOICE_STATE_READY;

        const bool blocked =
            needs_local && mano_asset_voice_runtime_local_loading(runtime);

        if (mano_asset_voice_runtime_stopping(runtime) ||
            (ready && has_work && !blocked)) {
            break;
        }

        mano_asset_voice_runtime_wait(runtime);
    }

    if (mano_asset_voice_runtime_stopping(runtime)) {
        unit.stop = true;
        mano_asset_voice_runtime_unlock(runtime);
        return unit;
    }

    if (needs_local) {
        unit.model = mano_asset_voice_runtime_inference(runtime);
    }

    if (mano_asset_voice_runtime_request_count(runtime) > 0U) {
        (void)mano_asset_voice_runtime_take_request(runtime, &unit.request);
    } else {
        unit.prepare = true;
        mano_asset_voice_runtime_set_preparing(runtime, true);

        (void)mano_asset_voice_runtime_take_prepare(runtime,
                                                    &unit.speaker_path);
    }

    mano_asset_voice_runtime_unlock(runtime);
    return unit;
}

void mano_asset_voice_worker_loop_run_worker(
    mano_asset_voice_runtime_t *runtime) {
    const bool needs_local = mano_asset_voice_runtime_local_needed(runtime);

    for (;;) {
        worker_unit_t unit = take_unit(runtime, needs_local);

        if (unit.stop) {
            return;
        }

        if (unit.prepare) {
            if (unit.speaker_path != NULL) {
                const mano_text_result_t voice_id =
                    mano_asset_voice_pipeline_ensure_cloned(runtime,
                                                            unit.speaker_path);

                if (voice_id.status != MANO_OK &&
                    !mano_asset_voice_runtime_is_cancelled(runtime)) {
                    mano_log_message(MANO_LOG_LEVEL_ERROR,
                                     "logUnexpectedErrorUnknown");
                }

                free(voice_id.text);
            }

            mano_asset_voice_runtime_lock(runtime);
            mano_asset_voice_runtime_set_preparing(runtime, false);
            mano_asset_voice_runtime_unlock(runtime);
        } else {
            mano_asset_voice_pipeline_run_request(runtime, unit.model,
                                                  &unit.request);

            mano_asset_voice_pipeline_emit_status(
                runtime, &unit.request, MANO_ASSET_VOICE_STATUS_CLEAR);

            mano_asset_voice_request_destroy(&unit.request);
        }

        free(unit.speaker_path);
    }
}
