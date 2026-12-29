#include "manotete/game/assets/voice_pipeline.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice_stages.h"

static bool runtime_cancelled(void *user) {
    return mano_asset_voice_runtime_is_cancelled(user);
}

void mano_asset_voice_pipeline_emit_status(
    mano_asset_voice_runtime_t *runtime,
    const mano_asset_voice_request_t *request,
    mano_asset_voice_status_t status) {
    const mano_asset_voice_status_event_t event = {
        .speaker = request->speaker,
        .scene = request->scene,
        .status = status,
    };

    mano_asset_voice_runtime_lock(runtime);
    mano_asset_voice_runtime_push_status(runtime, &event);
    mano_asset_voice_runtime_unlock(runtime);
}

void mano_asset_voice_pipeline_record_failure(
    mano_asset_voice_runtime_t *runtime, const char *path, size_t path_size,
    const char *reason) {
    bool recorded = false;

    mano_asset_voice_runtime_lock(runtime);

    recorded =
        mano_asset_voice_runtime_failures_add(runtime, path, path_size, reason);

    mano_asset_voice_runtime_unlock(runtime);

    if (recorded) {
        mano_log_message_args(MANO_LOG_LEVEL_ERROR, "logVoiceCloneFailedReason",
                              path, reason);
    }
}

mano_text_result_t
mano_asset_voice_pipeline_ensure_cloned(mano_asset_voice_runtime_t *runtime,
                                        const char *path) {
    char error[256] = {0};

    const mano_text_result_t voice_id = mano_asset_online_voice_ensure(
        mano_asset_voice_runtime_online_client(runtime),
        mano_asset_voice_runtime_online_config(runtime), path,
        mano_asset_voice_runtime_voice_ids(runtime), runtime_cancelled, runtime,
        error, sizeof(error), NULL);

    if (!mano_asset_voice_runtime_is_cancelled(runtime)) {
        mano_asset_voice_stages_mark_settled(runtime, path, strlen(path));

        if (voice_id.status != MANO_OK && voice_id.text == NULL &&
            error[0] != '\0') {
            mano_asset_voice_pipeline_record_failure(runtime, path,
                                                     strlen(path), error);
        }
    }

    return voice_id;
}

void mano_asset_voice_pipeline_run_request(
    mano_asset_voice_runtime_t *runtime, mano_bridge_t *model,
    const mano_asset_voice_request_t *request) {
    uint32_t sample_rate = 0U;
    bool speak = true;
    char *voice_id = NULL;

    // One gain for the whole utterance, fixed by its first measurable chunk
    // and reused by every later chunk: a per-chunk tracker moved the loudness
    // while the listener was still hearing the same sentence.
    mano_voice_loudness_lock_t *loudness = NULL;

    if (mano_voice_loudness_lock_create(&loudness) != MANO_OK) {
        speak = false;
    }

    if (speak) {
        if (request->reference_id != NULL && *request->reference_id != '\0') {
            char error[256] = {0};

            const mano_text_result_t ensured = mano_asset_online_voice_ensure(
                mano_asset_voice_runtime_online_client(runtime),
                mano_asset_voice_runtime_online_config(runtime),
                request->speaker_path,
                mano_asset_voice_runtime_voice_ids(runtime), runtime_cancelled,
                runtime, error, sizeof(error), request->reference_id);

            if (ensured.status == MANO_OK) {
                voice_id = ensured.text;
            }
        } else {
            const mano_text_result_t cloned =
                mano_asset_voice_pipeline_ensure_cloned(runtime,
                                                        request->speaker_path);

            if (cloned.status == MANO_OK) {
                voice_id = cloned.text;
            }
        }

        if (voice_id == NULL || *voice_id == '\0') {
            if (!mano_asset_voice_runtime_is_cancelled(runtime)) {
                mano_log_message(MANO_LOG_LEVEL_WARNING, "logSynthesisDropped");
            }

            speak = false;
        }
    }

    if (speak) {
        char *speech = NULL;
        bool translated = true;

        if (request->target_language != NULL &&
            *request->target_language != '\0') {
            translated = mano_asset_voice_stages_translate(runtime, model,
                                                           request, &speech);
        } else {
            speech = malloc(strlen(request->text) + 1U);

            if (speech != NULL) {
                memcpy(speech, request->text, strlen(request->text) + 1U);
            } else {
                translated = false;
            }
        }

        if (translated && speech != NULL) {
            sample_rate = mano_asset_voice_stages_synthesize(
                runtime, request, loudness, speech, voice_id);
        }

        free(speech);
    }

    free(voice_id);

    mano_asset_voice_stages_push_chunk(runtime, request, loudness, sample_rate,
                                       NULL, 0U, true);

    mano_voice_loudness_lock_destroy(loudness);
}
