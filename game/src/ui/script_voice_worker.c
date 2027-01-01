#include "manotete/game/ui/script_voice_worker.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/inference/bridge.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/ui/ui_text.h"

const char *mano_script_voice_phase_key(mano_script_voice_phase_t value) {
    switch (value) {
    case MANO_SCRIPT_VOICE_PHASE_LOAD_TRANSLATION:
        return "scriptVoiceStepLoadTranslation";
    case MANO_SCRIPT_VOICE_PHASE_TRANSLATE:
        return "scriptVoiceStepTranslate";
    case MANO_SCRIPT_VOICE_PHASE_PREPARE:
        return "scriptVoiceStepPrepare";
    case MANO_SCRIPT_VOICE_PHASE_SYNTHESIZE:
        return "scriptVoiceStepSynthesize";
    case MANO_SCRIPT_VOICE_PHASE_ENCODE:
        return "scriptVoiceStepEncode";
    default:
        return "scriptVoiceBusy";
    }
}

void mano_script_voice_set_phase(mano_script_voice_job_manager_t *manager,
                                 mano_script_voice_phase_t value) {
    atomic_store(&manager->phase, (int)value);
}

bool mano_script_voice_worker_fail(mano_script_voice_job_t *job,
                                   mano_script_voice_failure_t value) {
    job->error = value;
    return false;
}

static bool mano_script_voice_cancelled(void *user) {
    const atomic_bool *flag = user;
    return flag != NULL && atomic_load(flag);
}

bool mano_script_voice_worker_encode_speech(mano_script_voice_job_t *job,
                                            const int16_t *pcm,
                                            size_t sample_count,
                                            int sample_rate) {
    if (pcm == NULL || sample_count == 0 || sample_rate <= 0) {
        return mano_script_voice_worker_fail(job,
                                             MANO_SCRIPT_VOICE_FAILURE_BACKEND);
    }

    // Live playback normalizes each chunk at push_chunk; a saved voice needs
    // the same gain applied once before encoding, or it plays back quieter.
    (void)mano_voice_normalizer_normalize_clip_pcm16(pcm, sample_count);

    float *floats = malloc(sample_count * sizeof(*floats));

    if (floats == NULL) {
        return mano_script_voice_worker_fail(job,
                                             MANO_SCRIPT_VOICE_FAILURE_BACKEND);
    }

    for (size_t i = 0; i < sample_count; ++i) {
        floats[i] = (float)pcm[i] / 32767.0F;
    }

    (void)mano_file_io_make_dir(job->voice_dir_abs, strlen(job->voice_dir_abs));

    const mano_text_result_t staged = mano_file_temp_path(
        job->voice_abs, job->voice_abs != NULL ? strlen(job->voice_abs) : 0);

    bool ok = false;

    if (staged.status == MANO_OK) {
        const mano_mono_pcm_t source = {floats, sample_count, sample_rate};

        if (mano_audio_encode_ogg_mono(staged.text, strlen(staged.text),
                                       &source, 1U) == MANO_OK) {
            const mano_file_path_pair_t paths = {
                staged.text,
                strlen(staged.text),
                job->voice_abs,
                job->voice_abs != NULL ? strlen(job->voice_abs) : 0,
            };

            ok = mano_file_io_rename(&paths) == MANO_OK;

            if (!ok) {
                (void)mano_file_io_remove_quiet(staged.text,
                                                strlen(staged.text));
            }
        } else {
            (void)mano_file_io_remove_quiet(staged.text, strlen(staged.text));
        }

        free(staged.text);
    }

    free(floats);

    if (!ok) {
        return mano_script_voice_worker_fail(job,
                                             MANO_SCRIPT_VOICE_FAILURE_ASSET);
    }

    return true;
}

bool mano_script_voice_worker_prepare_local_bridge(
    mano_script_voice_job_manager_t *manager, mano_script_voice_job_t *job) {
    const bool local_translation = job->target_language != NULL &&
                                   job->target_language[0] != '\0' &&
                                   !job->mt_online;

    if (!local_translation || manager->local_bridge != NULL) {
        return true;
    }

    mano_script_voice_set_phase(manager,
                                MANO_SCRIPT_VOICE_PHASE_LOAD_TRANSLATION);

    const mano_bridge_result_t result = mano_bridge_translation_only(
        mano_script_voice_cancelled, &manager->cancelled);

    if (result.status != MANO_OK || result.bridge == NULL) {
        return mano_script_voice_worker_fail(job,
                                             MANO_SCRIPT_VOICE_FAILURE_BACKEND);
    }

    manager->local_bridge = result.bridge;
    return true;
}

bool mano_script_voice_worker_translate_speech(
    mano_script_voice_job_manager_t *manager, mano_script_voice_job_t *job,
    char **speech) {
    mano_script_voice_set_phase(manager, MANO_SCRIPT_VOICE_PHASE_TRANSLATE);
    char *translated = NULL;

    if (job->mt_online) {
        if (manager->online_client == NULL ||
            !mano_asset_online_voice_translate(
                manager->online_client, &job->online_config, job->text,
                job->text != NULL ? strlen(job->text) : 0, job->target_language,
                job->target_language != NULL ? strlen(job->target_language) : 0,
                job->terms, job->term_count, mano_script_voice_cancelled,
                &manager->cancelled, &translated)) {
            return mano_script_voice_worker_fail(
                job, MANO_SCRIPT_VOICE_FAILURE_BACKEND);
        }
    } else {
        if (manager->local_bridge == NULL) {
            return mano_script_voice_worker_fail(
                job, MANO_SCRIPT_VOICE_FAILURE_BACKEND);
        }

        if (!mano_bridge_translation_ready(manager->local_bridge)) {
            mano_script_voice_set_phase(
                manager, MANO_SCRIPT_VOICE_PHASE_LOAD_TRANSLATION);

            if (!mano_bridge_load_translation(manager->local_bridge,
                                              mano_script_voice_cancelled,
                                              &manager->cancelled)) {
                return mano_script_voice_worker_fail(
                    job, MANO_SCRIPT_VOICE_FAILURE_BACKEND);
            }

            mano_script_voice_set_phase(manager,
                                        MANO_SCRIPT_VOICE_PHASE_TRANSLATE);
        }

        const mano_text_result_t result = mano_bridge_translate(
            manager->local_bridge, job->text,
            job->text != NULL ? strlen(job->text) : 0, job->target_language,
            job->target_language != NULL ? strlen(job->target_language) : 0,
            job->terms, job->term_count, mano_script_voice_cancelled,
            &manager->cancelled);

        if (result.status != MANO_OK || result.text == NULL ||
            result.text[0] == '\0') {
            free(result.text);

            return mano_script_voice_worker_fail(
                job, MANO_SCRIPT_VOICE_FAILURE_BACKEND);
        }

        translated = result.text;
    }

    if (translated == NULL || translated[0] == '\0') {
        free(translated);

        return mano_script_voice_worker_fail(job,
                                             MANO_SCRIPT_VOICE_FAILURE_BACKEND);
    }

    free(*speech);
    *speech = translated;
    return true;
}

typedef struct mano_script_voice_pcm_sink {
    int16_t *items;
    size_t count;
    size_t capacity;
    int sample_rate;
    bool failed;
} mano_script_voice_pcm_sink_t;

static void mano_script_voice_on_pcm(const int16_t *samples,
                                     size_t sample_count, uint32_t sample_rate,
                                     void *user) {
    mano_script_voice_pcm_sink_t *sink = user;

    if (sink->sample_rate == 0 && sample_rate > 0) {
        sink->sample_rate = (int)sample_rate;
    }

    if (samples == NULL || sample_count == 0 ||
        sink->count + sample_count > SIZE_MAX / sizeof(*samples)) {
        return;
    }

    if (sink->count + sample_count > sink->capacity) {
        size_t capacity = sink->capacity == 0U ? 4096U : sink->capacity * 2U;

        while (capacity < sink->count + sample_count) {
            capacity *= 2U;
        }

        int16_t *items = realloc(sink->items, capacity * sizeof(*items));

        if (items == NULL) {
            sink->failed = true;
            return;
        }

        sink->items = items;
        sink->capacity = capacity;
    }

    memcpy(sink->items + sink->count, samples, sample_count * sizeof(*samples));
    sink->count += sample_count;
}

bool mano_script_voice_worker_synthesize_online(
    mano_script_voice_job_manager_t *manager, mano_script_voice_job_t *job,
    const char *speech, int16_t **pcm, size_t *sample_count, int *sample_rate) {
    char error[256] = {0};

    const mano_text_result_t voice_id = mano_asset_online_voice_ensure(
        manager->online_client, &job->online_config, job->voice_sample,
        &manager->online_voices, mano_script_voice_cancelled,
        &manager->cancelled, error, sizeof(error), job->reference_id);

    if (voice_id.status != MANO_OK || voice_id.text == NULL ||
        voice_id.text[0] == '\0') {
        if (!atomic_load(&manager->cancelled)) {
            if (error[0] == '\0') {
                (void)mano_locale_tr(mano_locale_instance(),
                                     "logVoiceCloneFailed", 19);
            } else {
                (void)mano_locale_tr(mano_locale_instance(),
                                     "logVoiceCloneFailedReason", 25);
            }
        }

        free(voice_id.text);

        return mano_script_voice_worker_fail(job,
                                             MANO_SCRIPT_VOICE_FAILURE_ASSET);
    }

    mano_script_voice_set_phase(manager, MANO_SCRIPT_VOICE_PHASE_SYNTHESIZE);
    mano_script_voice_pcm_sink_t sink = {0};

    const bool streamed = mano_asset_online_voice_synthesize(
        manager->online_client, &job->online_config, speech,
        speech != NULL ? strlen(speech) : 0, voice_id.text,
        job->target_language != NULL && job->target_language[0] != '\0'
            ? job->language
            : "",
        job->tone, mano_script_voice_cancelled, &manager->cancelled,
        mano_script_voice_on_pcm, &sink);

    free(voice_id.text);

    if (!streamed || atomic_load(&manager->cancelled) || sink.failed ||
        sink.count == 0 || sink.sample_rate <= 0) {
        free(sink.items);

        return mano_script_voice_worker_fail(job,
                                             MANO_SCRIPT_VOICE_FAILURE_BACKEND);
    }

    *pcm = sink.items;
    *sample_count = sink.count;
    *sample_rate = sink.sample_rate;
    return true;
}

void mano_script_voice_run_job(mano_script_voice_job_manager_t *manager,
                               mano_script_voice_job_t *job) {
    if (job == NULL || job->error != MANO_SCRIPT_VOICE_FAILURE_NONE ||
        (job->cancelled != NULL && atomic_load(job->cancelled))) {
        if (job != NULL) {
            job->done = true;
        }

        return;
    }

    if (!mano_script_voice_worker_prepare_local_bridge(manager, job)) {
        job->done = true;
        return;
    }

    if (manager->online_client == NULL) {
        manager->online_client = mano_dashscope_client_create();
    }

    if (manager->online_client == NULL) {
        (void)mano_script_voice_worker_fail(job,
                                            MANO_SCRIPT_VOICE_FAILURE_BACKEND);

        job->done = true;
        return;
    }

    char *speech = NULL;

    if (job->target_language != NULL && job->target_language[0] != '\0' &&
        !mano_script_voice_worker_translate_speech(manager, job, &speech)) {
        free(speech);
        job->done = true;
        return;
    }

    if (speech == NULL) {
        const size_t size = job->text != NULL ? strlen(job->text) : 0U;
        speech = mano_ui_text_duplicate(job->text, size);

        if (speech == NULL) {
            (void)mano_script_voice_worker_fail(
                job, MANO_SCRIPT_VOICE_FAILURE_BACKEND);

            job->done = true;
            return;
        }
    }

    mano_script_voice_set_phase(manager, MANO_SCRIPT_VOICE_PHASE_PREPARE);
    int16_t *pcm = NULL;
    size_t sample_count = 0;
    int sample_rate = 0;

    if (!mano_script_voice_worker_synthesize_online(
            manager, job, speech, &pcm, &sample_count, &sample_rate)) {
        free(speech);
        job->done = true;
        return;
    }

    free(job->spoken_text);
    job->spoken_text = speech;
    mano_script_voice_set_phase(manager, MANO_SCRIPT_VOICE_PHASE_ENCODE);

    if (!mano_script_voice_worker_encode_speech(job, pcm, sample_count,
                                                sample_rate)) {
        job->error = MANO_SCRIPT_VOICE_FAILURE_ASSET;
    }

    free(pcm);
    job->done = true;
}
