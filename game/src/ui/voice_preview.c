#include "manotete/game/ui/voice_preview.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/clip.h"

typedef struct mano_preview_decode {
    mano_clip_t *clip;
    bool ok;
    atomic_bool done;
    atomic_int refs;
} mano_preview_decode_t;

struct mano_voice_preview {
    mano_background_task_set_t *decoders;
    mano_preview_decode_t *decode;
    mano_audio_t *audio;
    char *source;
    float remaining;
    bool audible;
    bool failure;
};

static void mano_preview_decode_release(mano_preview_decode_t *job) {
    if (job == NULL) {
        return;
    }

    if (atomic_fetch_sub_explicit(&job->refs, 1, memory_order_acq_rel) == 1) {
        mano_clip_destroy(job->clip);
        free(job);
    }
}

static void mano_preview_decode_run(void *context) {
    mano_preview_decode_t *job = context;
    /* The path is carried inside the job so the worker never borrows caller
       memory that a new play or destroy could release. */
    char *path = (char *)job + sizeof(*job);

    const mano_clip_result_t decoded = mano_audio_decode(path, strlen(path));
    job->clip = decoded.value;

    job->ok = decoded.status == MANO_OK && decoded.value != NULL &&
              mano_clip_sample_rate(decoded.value) > 0 &&
              mano_clip_frame_count(decoded.value) > 0U;

    atomic_store_explicit(&job->done, true, memory_order_release);
    mano_preview_decode_release(job);
}

mano_voice_preview_t *mano_voice_preview_create(void) {
    mano_voice_preview_t *preview = calloc(1U, sizeof(*preview));

    if (preview == NULL) {
        return NULL;
    }

    if (mano_background_task_set_create(&preview->decoders) != MANO_OK) {
        free(preview);
        return NULL;
    }

    return preview;
}

void mano_voice_preview_destroy(mano_voice_preview_t *preview) {
    if (preview == NULL) {
        return;
    }

    mano_voice_preview_stop(preview);
    mano_background_task_set_destroy(preview->decoders);
    free(preview);
}

void mano_voice_preview_play(mano_voice_preview_t *preview, mano_audio_t *audio,
                             const char *source, size_t source_size,
                             const char *path, size_t path_size) {
    if (preview == NULL) {
        return;
    }

    mano_voice_preview_stop(preview);

    if (path == NULL || path_size == 0U) {
        return;
    }

    const size_t source_len = source == NULL ? 0U : source_size;
    char *source_copy = malloc(source_len + 1U);

    if (source_copy == NULL) {
        return;
    }

    if (source_len != 0U) {
        memcpy(source_copy, source, source_len);
    }

    source_copy[source_len] = '\0';

    mano_preview_decode_t *job = calloc(1U, sizeof(*job) + path_size + 1U);

    if (job == NULL) {
        free(source_copy);
        return;
    }

    char *path_copy = (char *)job + sizeof(*job);
    memcpy(path_copy, path, path_size);
    path_copy[path_size] = '\0';

    atomic_init(&job->done, false);
    atomic_init(&job->refs, 2);

    const mano_background_task_t task = {
        .run = mano_preview_decode_run,
        .context = job,
    };

    if (mano_background_task_set_start(preview->decoders, task) != MANO_OK) {
        atomic_store_explicit(&job->done, true, memory_order_release);
        mano_preview_decode_release(job);
    }

    preview->decode = job;
    preview->audio = audio;
    preview->source = source_copy;
}

void mano_voice_preview_update(mano_voice_preview_t *preview, float delta) {
    if (preview == NULL) {
        return;
    }

    mano_background_task_set_reap(preview->decoders);

    if (preview->decode != NULL &&
        atomic_load_explicit(&preview->decode->done, memory_order_acquire)) {
        mano_preview_decode_t *job = preview->decode;
        preview->decode = NULL;

        if (job->ok && preview->audio != NULL) {
            (void)mano_audio_append_dry_voice(preview->audio, job->clip,
                                              preview);

            const int rate = mano_clip_sample_rate(job->clip);

            preview->remaining =
                rate > 0 ? (float)mano_clip_frame_count(job->clip) / (float)rate
                         : 0.0F;

            preview->audible = preview->remaining > 0.0F;

            if (!preview->audible) {
                free(preview->source);
                preview->source = NULL;
                preview->audio = NULL;
            }
        } else {
            preview->failure = !job->ok;
            free(preview->source);
            preview->source = NULL;
            preview->audio = NULL;
        }

        mano_preview_decode_release(job);
    }

    if (!preview->audible) {
        return;
    }

    preview->remaining -= delta;

    if (preview->remaining > 0.0F) {
        return;
    }

    preview->remaining = 0.0F;
    preview->audible = false;
    free(preview->source);
    preview->source = NULL;
    preview->audio = NULL;

    /* The channel ends on its own; stopping it here would cut the tail,
       because the device starts a dry voice a few buffers after the append. */
}

void mano_voice_preview_stop(mano_voice_preview_t *preview) {
    if (preview == NULL) {
        return;
    }

    mano_background_task_set_reap(preview->decoders);

    if (preview->audio != NULL && preview->audible) {
        mano_audio_stop_voices(preview->audio, preview);
    }

    mano_preview_decode_release(preview->decode);
    preview->decode = NULL;
    preview->audio = NULL;
    free(preview->source);
    preview->source = NULL;
    preview->remaining = 0.0F;
    preview->audible = false;
    preview->failure = false;
}

bool mano_voice_preview_active(const mano_voice_preview_t *preview) {
    return preview != NULL && (preview->decode != NULL || preview->audible);
}

const char *mano_voice_preview_source(const mano_voice_preview_t *preview) {
    return preview == NULL || preview->source == NULL ? "" : preview->source;
}

bool mano_voice_preview_failed(mano_voice_preview_t *preview) {
    if (preview == NULL) {
        return false;
    }

    const bool failure = preview->failure;
    preview->failure = false;
    return failure;
}
