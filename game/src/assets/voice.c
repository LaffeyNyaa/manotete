#include "manotete/game/assets/voice.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice_runtime.h"
#include "manotete/game/assets/voice_worker_loop.h"

struct mano_asset_voice {
    mano_asset_voice_runtime_t *runtime;
    bool running;
    bool stopping;
};

mano_asset_voice_t *mano_asset_voice_create(void) {
    mano_asset_voice_t *voice = calloc(1U, sizeof(*voice));

    if (voice == NULL) {
        return NULL;
    }

    voice->runtime = mano_asset_voice_runtime_create();

    if (voice->runtime == NULL) {
        free(voice);
        return NULL;
    }

    return voice;
}

void mano_asset_voice_destroy(mano_asset_voice_t *voice) {
    if (voice == NULL) {
        return;
    }

    mano_asset_voice_stop(voice);
    mano_asset_voice_runtime_destroy(voice->runtime);
    free(voice);
}

bool mano_asset_voice_start(mano_asset_voice_t *voice, bool translation,
                            const mano_asset_voice_backend_t *backend) {
    if (voice == NULL || backend == NULL || voice->running || voice->stopping) {
        return false;
    }

    const bool local_translation = translation && !backend->mt_online;

    mano_log_message(MANO_LOG_LEVEL_INFO, "logOnlineVoiceEnabled");
    voice->running = true;

    const bool started = mano_asset_voice_runtime_start(
        voice->runtime, translation, backend->mt_online, &backend->online,
        local_translation,
        local_translation ? mano_asset_voice_worker_loop_run_loader : NULL,
        mano_asset_voice_worker_loop_run_worker);

    if (!started) {
        voice->running = false;
        voice->stopping = true;
        mano_log_message(MANO_LOG_LEVEL_WARNING, "logVoiceThreadFailed");

        mano_asset_voice_runtime_set_state(voice->runtime,
                                           MANO_ASSET_VOICE_STATE_FAILED);

        mano_asset_voice_runtime_notify_all(voice->runtime);
        return false;
    }

    return true;
}

void mano_asset_voice_stop(mano_asset_voice_t *voice) {
    if (voice == NULL) {
        return;
    }

    mano_asset_voice_runtime_cancel(voice->runtime);
    mano_asset_voice_runtime_lock(voice->runtime);

    if (voice->stopping) {
        mano_asset_voice_runtime_unlock(voice->runtime);
        return;
    }

    voice->stopping = true;
    mano_asset_voice_runtime_set_stopping(voice->runtime, true);
    mano_asset_voice_runtime_clear_prepares(voice->runtime);
    mano_asset_voice_runtime_settled_clear(voice->runtime);
    mano_asset_voice_runtime_set_preparing(voice->runtime, false);

    if (mano_asset_voice_runtime_state(voice->runtime) ==
        MANO_ASSET_VOICE_STATE_LOADING) {
        mano_asset_voice_runtime_set_state(voice->runtime,
                                           MANO_ASSET_VOICE_STATE_FAILED);
    }

    mano_asset_voice_runtime_notify_all(voice->runtime);
    mano_asset_voice_runtime_unlock(voice->runtime);
}

mano_asset_voice_state_t
mano_asset_voice_state(const mano_asset_voice_t *voice) {
    if (voice == NULL) {
        return MANO_ASSET_VOICE_STATE_FAILED;
    }

    mano_asset_voice_runtime_lock(voice->runtime);

    const mano_asset_voice_state_t state =
        mano_asset_voice_runtime_state(voice->runtime);

    mano_asset_voice_runtime_unlock(voice->runtime);
    return state;
}

mano_asset_voice_phase_t
mano_asset_voice_phase(const mano_asset_voice_t *voice) {
    if (voice == NULL) {
        return MANO_ASSET_VOICE_PHASE_SPEECH;
    }

    mano_asset_voice_runtime_lock(voice->runtime);

    const mano_asset_voice_phase_t phase =
        mano_asset_voice_runtime_phase(voice->runtime);

    mano_asset_voice_runtime_unlock(voice->runtime);
    return phase;
}

uint32_t
mano_asset_voice_enqueue(mano_asset_voice_t *voice,
                         const mano_asset_voice_submission_t *submission) {
    if (voice == NULL || submission == NULL || submission->text == NULL ||
        submission->text_size == 0U) {
        return 0U;
    }

    mano_asset_voice_runtime_lock(voice->runtime);

    const char *tts_provider =
        mano_asset_voice_runtime_online_config(voice->runtime)->tts_provider;

    const mano_asset_voice_source_t source = {
        .provider = tts_provider,
        .provider_size = tts_provider != NULL ? strlen(tts_provider) : 0U,
        .sample = submission->speaker_path,
        .sample_size = submission->speaker_path_size,
        .reference_id = submission->reference_id,
        .reference_size = submission->reference_size,
    };

    uint32_t utterance = 0U;

    if (mano_asset_voice_source_available(source) && !voice->stopping &&
        mano_asset_voice_runtime_state(voice->runtime) ==
            MANO_ASSET_VOICE_STATE_READY &&
        mano_asset_voice_runtime_request_count(voice->runtime) <
            MANO_ASSET_VOICE_REQUEST_CAPACITY) {
        utterance =
            submission->utterance != 0U
                ? submission->utterance
                : mano_asset_voice_runtime_next_utterance(voice->runtime);

        mano_asset_voice_submission_t copy = *submission;
        copy.utterance = utterance;

        if (tts_provider != NULL &&
            strcmp(tts_provider, MANO_FISHAUDIO_PROVIDER_ID) != 0) {
            copy.reference_id = NULL;
            copy.reference_size = 0U;
        }

        if (submission->target_language == NULL ||
            submission->target_language_size == 0U) {
            copy.terms = NULL;
            copy.term_count = 0U;
        }

        if (!mano_asset_voice_runtime_push_request(voice->runtime, &copy)) {
            utterance = 0U;
        } else {
            mano_asset_voice_runtime_notify_all(voice->runtime);
        }
    }

    mano_asset_voice_runtime_unlock(voice->runtime);
    return utterance;
}

void mano_asset_voice_prepare(mano_asset_voice_t *voice, const char *path,
                              size_t path_size) {
    if (voice == NULL || path == NULL || path_size == 0U) {
        return;
    }

    mano_asset_voice_runtime_lock(voice->runtime);

    const char *tts_provider =
        mano_asset_voice_runtime_online_config(voice->runtime)->tts_provider;

    const bool fish = tts_provider != NULL &&
                      strcmp(tts_provider, MANO_FISHAUDIO_PROVIDER_ID) == 0;

    if (!fish && !voice->stopping &&
        mano_asset_voice_runtime_state(voice->runtime) ==
            MANO_ASSET_VOICE_STATE_READY) {
        if (mano_asset_voice_runtime_push_prepare(voice->runtime, path,
                                                  path_size)) {
            mano_asset_voice_runtime_notify_all(voice->runtime);
        }
    }

    mano_asset_voice_runtime_unlock(voice->runtime);
}

size_t mano_asset_voice_prepare_pending(const mano_asset_voice_t *voice) {
    if (voice == NULL) {
        return 0U;
    }

    mano_asset_voice_runtime_lock(voice->runtime);

    const size_t pending =
        mano_asset_voice_runtime_prepare_count(voice->runtime) +
        (mano_asset_voice_runtime_preparing(voice->runtime) ? 1U : 0U);

    mano_asset_voice_runtime_unlock(voice->runtime);
    return pending;
}

bool mano_asset_voice_prepared(const mano_asset_voice_t *voice,
                               const char *path, size_t path_size) {
    if (voice == NULL || path == NULL) {
        return false;
    }

    mano_asset_voice_runtime_lock(voice->runtime);

    const char *tts_provider =
        mano_asset_voice_runtime_online_config(voice->runtime)->tts_provider;

    const bool fish = tts_provider != NULL &&
                      strcmp(tts_provider, MANO_FISHAUDIO_PROVIDER_ID) == 0;

    const bool done = fish || mano_asset_voice_runtime_settled_has(
                                  voice->runtime, path, path_size);

    mano_asset_voice_runtime_unlock(voice->runtime);
    return done;
}

const char *mano_asset_voice_failure(const mano_asset_voice_t *voice) {
    if (voice == NULL) {
        return "";
    }

    mano_asset_voice_runtime_lock(voice->runtime);

    const char *reason =
        mano_asset_voice_runtime_failure_reason(voice->runtime);

    mano_asset_voice_runtime_unlock(voice->runtime);
    return reason;
}

size_t mano_asset_voice_failure_count(const mano_asset_voice_t *voice) {
    if (voice == NULL) {
        return 0U;
    }

    mano_asset_voice_runtime_lock(voice->runtime);
    const size_t count = mano_asset_voice_runtime_failure_count(voice->runtime);
    mano_asset_voice_runtime_unlock(voice->runtime);
    return count;
}

bool mano_asset_voice_poll(mano_asset_voice_t *voice,
                           mano_asset_voice_chunk_t *out) {
    if (voice == NULL || out == NULL) {
        return false;
    }

    mano_asset_voice_runtime_lock(voice->runtime);
    const bool taken = mano_asset_voice_runtime_pop_result(voice->runtime, out);
    mano_asset_voice_runtime_unlock(voice->runtime);
    return taken;
}

void mano_asset_voice_chunk_destroy(mano_asset_voice_chunk_t *chunk) {
    if (chunk == NULL) {
        return;
    }

    free(chunk->samples);
    chunk->samples = NULL;
    chunk->frame_count = 0U;
}

bool mano_asset_voice_poll_status(mano_asset_voice_t *voice,
                                  mano_asset_voice_status_event_t *out) {
    if (voice == NULL || out == NULL) {
        return false;
    }

    mano_asset_voice_runtime_lock(voice->runtime);
    const bool taken = mano_asset_voice_runtime_pop_status(voice->runtime, out);
    mano_asset_voice_runtime_unlock(voice->runtime);
    return taken;
}
