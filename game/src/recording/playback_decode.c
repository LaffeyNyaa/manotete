#include "manotete/game/recording/playback_decode.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/recording/recording_text.h"
#include "manotete/game/recording/replay_state.h"

typedef struct mano_decode_job {
    mano_voice_decode_sink_t *sink;
    char *path;
    size_t event;
    uint64_t epoch;
    uint64_t offset_ms;
    uint32_t utterance;
    bool for_seek;
    bool history;
} mano_decode_job_t;

struct mano_voice_decode_sink {
    SDL_Mutex *mutex;
    mano_voice_decode_result_list_t results;
    mano_voice_clip_cache_t *cache;
};

static void decode_job_run(void *context) {
    mano_decode_job_t *job = context;

    mano_voice_decode_result_t result = {
        .event = job->event,
        .epoch = job->epoch,
        .for_seek = job->for_seek,
        .history = job->history,
        .utterance = job->utterance,
    };

    mano_clip_result_t decoded =
        mano_audio_decode(job->path, strlen(job->path));

    if (decoded.status != MANO_OK || decoded.value == NULL ||
        mano_clip_sample_count(decoded.value) == 0U) {
        mano_log_message_args(MANO_LOG_LEVEL_WARNING,
                              "logVoiceSampleReadFailed", job->path);

        mano_clip_destroy(decoded.value);
    } else {
        const float *samples = mano_clip_const_samples(decoded.value);
        size_t count = mano_clip_sample_count(decoded.value);
        int rate = mano_clip_sample_rate(decoded.value);
        mano_clip_t *cached = NULL;

        if (samples != NULL && rate > 0 &&
            mano_clip_create_copy(samples, count, rate, &cached) == MANO_OK) {
            mano_voice_clip_cache_insert(job->sink->cache, job->path,
                                         strlen(job->path), cached);
        }

        if (job->for_seek) {
            result.clip =
                mano_replay_state_trim_voice(decoded.value, job->offset_ms);

            if (result.clip != NULL) {
                result.ok = true;
            }

            mano_clip_destroy(decoded.value);
        } else {
            result.clip = decoded.value;
            result.ok = true;
        }
    }

    SDL_LockMutex(job->sink->mutex);

    if (job->sink->results.count == job->sink->results.capacity) {
        size_t next = job->sink->results.capacity == 0U
                          ? 8U
                          : job->sink->results.capacity * 2U;

        mano_voice_decode_result_t *items =
            realloc(job->sink->results.items, next * sizeof(*items));

        if (items != NULL) {
            job->sink->results.items = items;
            job->sink->results.capacity = next;
        }
    }

    if (job->sink->results.count < job->sink->results.capacity) {
        job->sink->results.items[job->sink->results.count++] = result;
    } else {
        mano_clip_destroy(result.clip);
    }

    SDL_UnlockMutex(job->sink->mutex);
    free(job->path);
    free(job);
}

mano_voice_decode_sink_t *mano_voice_decode_sink_create(void) {
    mano_voice_decode_sink_t *sink = calloc(1U, sizeof(*sink));

    if (sink == NULL) {
        return NULL;
    }

    sink->mutex = SDL_CreateMutex();
    sink->cache = mano_voice_clip_cache_create();

    if (sink->mutex == NULL || sink->cache == NULL) {
        mano_voice_decode_sink_destroy(sink);
        return NULL;
    }

    return sink;
}

void mano_voice_decode_sink_destroy(mano_voice_decode_sink_t *sink) {
    if (sink == NULL) {
        return;
    }

    mano_voice_decode_result_list_destroy(&sink->results);
    mano_voice_clip_cache_destroy(sink->cache);

    if (sink->mutex != NULL) {
        SDL_DestroyMutex(sink->mutex);
    }

    free(sink);
}

mano_voice_clip_cache_t *
mano_voice_decode_sink_cache(const mano_voice_decode_sink_t *sink) {
    return sink == NULL ? NULL : sink->cache;
}

void mano_voice_decode_result_list_destroy(
    mano_voice_decode_result_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t i = 0U; i < list->count; ++i) {
        mano_clip_destroy(list->items[i].clip);
    }

    free(list->items);
    memset(list, 0, sizeof(*list));
}

bool mano_playback_decode_submit(mano_voice_decode_sink_t *sink,
                                 const mano_task_pool_t *workers, size_t event,
                                 uint64_t epoch, const char *path,
                                 size_t path_size, bool for_seek,
                                 uint64_t offset_ms, bool history,
                                 uint32_t utterance) {
    if (sink == NULL || workers == NULL || path == NULL) {
        return false;
    }

    mano_decode_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return false;
    }

    job->sink = sink;
    job->path = malloc(path_size + 1U);

    if (job->path == NULL) {
        free(job);
        return false;
    }

    memcpy(job->path, path, path_size);
    job->path[path_size] = '\0';
    job->event = event;
    job->epoch = epoch;
    job->offset_ms = offset_ms;
    job->utterance = utterance;
    job->for_seek = for_seek;
    job->history = history;

    mano_task_pool_job_t work = {
        .run = decode_job_run,
        .context = job,
    };

    if (mano_task_pool_submit(workers, work, (mano_task_pool_job_t){0}) !=
        MANO_OK) {
        free(job->path);
        free(job);
        return false;
    }

    return true;
}

void mano_playback_decode_take_results(const mano_voice_decode_sink_t *sink,
                                       mano_voice_decode_result_list_t *out) {
    if (sink == NULL || out == NULL) {
        return;
    }

    SDL_LockMutex(sink->mutex);
    *out = sink->results;
    memset(&sink->results, 0, sizeof(sink->results));
    SDL_UnlockMutex(sink->mutex);
}

void mano_playback_decode_append_results(
    mano_voice_decode_sink_t *sink,
    const mano_voice_decode_result_list_t *results) {
    if (sink == NULL || results == NULL || results->count == 0U) {
        return;
    }

    SDL_LockMutex(sink->mutex);

    for (size_t i = 0U; i < results->count; ++i) {
        if (sink->results.count == sink->results.capacity) {
            size_t next =
                sink->results.capacity == 0U ? 8U : sink->results.capacity * 2U;

            mano_voice_decode_result_t *items =
                realloc(sink->results.items, next * sizeof(*items));

            if (items == NULL) {
                break;
            }

            sink->results.items = items;
            sink->results.capacity = next;
        }

        sink->results.items[sink->results.count++] = results->items[i];
    }

    SDL_UnlockMutex(sink->mutex);
}
