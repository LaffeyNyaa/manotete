#include "manotete/game/video/encoder_worker.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/video/encoder.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/video/pcm_block_reader.h"

#define QUEUE_LIMIT 4U
#define EXPORT_SAMPLE_RATE 48000

struct mano_video_encoder_worker {
    char *path;
    char *pcm_path;
    int width;
    int height;
    int frame_rate;

    SDL_Thread *thread;
    SDL_Mutex *mutex;
    SDL_Condition *wake;

    uint8_t *queue[QUEUE_LIMIT];
    size_t queue_size[QUEUE_LIMIT];
    size_t queue_head;
    size_t queue_tail;
    size_t queue_count;

    bool finish_requested;
    bool cancel_requested;
    _Atomic bool finished;
    _Atomic bool failed;
    _Atomic bool unsupported;
    _Atomic size_t encoded;
    _Atomic int error;
};

static void clear_queue(mano_video_encoder_worker_t *worker) {
    for (size_t i = 0; i < QUEUE_LIMIT; ++i) {
        free(worker->queue[i]);
        worker->queue[i] = NULL;
        worker->queue_size[i] = 0U;
    }

    worker->queue_head = 0U;
    worker->queue_tail = 0U;
    worker->queue_count = 0U;
}

static void worker_stop(mano_video_encoder_worker_t *worker,
                        mano_encoder_t *encoder, bool opened,
                        mano_encoder_failure_t cause) {
    if (opened) {
        mano_encoder_cancel(encoder);
    }

    const int status = cause == MANO_ENCODER_FAILURE_NONE
                           ? MANO_ENCODER_FAILURE_VIDEO_FAILED
                           : (int)cause;

    atomic_store(&worker->error, status);

    atomic_store(&worker->unsupported,
                 cause == MANO_ENCODER_FAILURE_UNSUPPORTED);

    atomic_store(&worker->failed, cause != MANO_ENCODER_FAILURE_NONE);
    atomic_store(&worker->finished, true);
}

static bool worker_stop_requested(mano_video_encoder_worker_t *worker) {
    SDL_LockMutex(worker->mutex);
    const bool stopped = worker->cancel_requested;
    SDL_UnlockMutex(worker->mutex);
    return stopped;
}

// Returns true when the worker is draining (no more frames are coming), false
// when a frame was taken. A NULL frame with false means the queue was empty
// because the call was woken without a frame.
static bool worker_await_frame(mano_video_encoder_worker_t *worker,
                               uint8_t **out_frame, size_t *out_size) {
    bool draining = false;

    SDL_LockMutex(worker->mutex);

    while (!worker->cancel_requested && !worker->finish_requested &&
           worker->queue_count == 0U) {
        SDL_WaitCondition(worker->wake, worker->mutex);
    }

    if (!worker->cancel_requested) {
        if (worker->queue_count > 0U) {
            *out_frame = worker->queue[worker->queue_head];
            *out_size = worker->queue_size[worker->queue_head];
            worker->queue[worker->queue_head] = NULL;
            worker->queue_size[worker->queue_head] = 0U;
            worker->queue_head = (worker->queue_head + 1U) % QUEUE_LIMIT;
            --worker->queue_count;
        } else {
            draining = true;
        }
    }

    SDL_UnlockMutex(worker->mutex);
    return draining;
}

static bool worker_write_frame(mano_video_encoder_worker_t *worker,
                               mano_encoder_t *encoder,
                               mano_video_pcm_block_reader_t *reader,
                               int16_t *audio, size_t frames,
                               const uint8_t *rgba) {
    (void)mano_video_pcm_block_reader_read(reader, audio, frames);

    if (!mano_encoder_write_audio(encoder, audio, frames) ||
        !mano_encoder_write_video(encoder, rgba)) {
        const mano_encoder_failure_t cause = mano_encoder_error(encoder);

        worker_stop(worker, encoder, true,
                    cause == MANO_ENCODER_FAILURE_NONE
                        ? MANO_ENCODER_FAILURE_VIDEO_FAILED
                        : cause);

        return false;
    }

    atomic_fetch_add(&worker->encoded, 1U);
    return true;
}

static void worker_drain_tail(mano_video_encoder_worker_t *worker,
                              mano_encoder_t *encoder, SDL_IOStream *pcm,
                              mano_video_pcm_block_reader_t *reader,
                              int16_t *audio, size_t frames) {
    const size_t wanted = frames * 2U;

    while (SDL_GetIOStatus(pcm) == SDL_IO_STATUS_READY) {
        const size_t read =
            mano_video_pcm_block_reader_read(reader, audio, frames);

        if (read == 0U) {
            break;
        }

        if (!mano_encoder_write_audio(encoder, audio, frames)) {
            worker_stop(worker, encoder, true, mano_encoder_error(encoder));
            return;
        }

        if (read < wanted) {
            break;
        }
    }

    if (!mano_encoder_finish(encoder)) {
        worker_stop(worker, encoder, true, mano_encoder_error(encoder));
        return;
    }

    worker_stop(worker, encoder, false, MANO_ENCODER_FAILURE_NONE);
}

static int worker_run(void *context) {
    mano_video_encoder_worker_t *worker = context;
    mano_encoder_t *encoder = mano_encoder_create();
    bool opened = false;

    if (encoder == NULL) {
        worker_stop(worker, NULL, false, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return 0;
    }

    if (worker_stop_requested(worker)) {
        worker_stop(worker, encoder, false, MANO_ENCODER_FAILURE_NONE);
        mano_encoder_destroy(encoder);
        return 0;
    }

    const mano_encoder_config_t config = {
        .path = worker->path,
        .width = worker->width,
        .height = worker->height,
        .frame_rate = worker->frame_rate,
    };

    if (!mano_encoder_open(encoder, &config)) {
        worker_stop(worker, encoder, true, mano_encoder_error(encoder));
        mano_encoder_destroy(encoder);
        return 0;
    }

    opened = true;

    const int samples_per_frame =
        worker->frame_rate > 0 ? EXPORT_SAMPLE_RATE / worker->frame_rate : 0;

    if (samples_per_frame <= 0 || worker->width <= 0 || worker->height <= 0) {
        worker_stop(worker, encoder, true, MANO_ENCODER_FAILURE_OPEN_FAILED);
        mano_encoder_destroy(encoder);
        return 0;
    }

    SDL_IOStream *pcm = SDL_IOFromFile(worker->pcm_path, "rb");

    if (pcm == NULL) {
        worker_stop(worker, encoder, true, MANO_ENCODER_FAILURE_AUDIO_FAILED);
        mano_encoder_destroy(encoder);
        return 0;
    }

    int16_t *audio = calloc((size_t)samples_per_frame * 2U, sizeof(int16_t));

    mano_video_pcm_block_reader_t *reader =
        mano_video_pcm_block_reader_create(pcm);

    if (audio == NULL || reader == NULL) {
        free(audio);
        mano_video_pcm_block_reader_destroy(reader);
        SDL_CloseIO(pcm);
        worker_stop(worker, encoder, true, MANO_ENCODER_FAILURE_AUDIO_FAILED);
        mano_encoder_destroy(encoder);
        return 0;
    }

    for (;;) {
        uint8_t *frame = NULL;
        size_t frame_size = 0U;
        const bool draining = worker_await_frame(worker, &frame, &frame_size);

        if (worker_stop_requested(worker)) {
            free(frame);
            worker_stop(worker, encoder, true, MANO_ENCODER_FAILURE_NONE);
            break;
        }

        if (frame != NULL) {
            const bool ok =
                worker_write_frame(worker, encoder, reader, audio,
                                   (size_t)samples_per_frame, frame);

            free(frame);

            if (!ok) {
                break;
            }

            continue;
        }

        if (!draining) {
            continue;
        }

        worker_drain_tail(worker, encoder, pcm, reader, audio,
                          (size_t)samples_per_frame);

        break;
    }

    mano_video_pcm_block_reader_destroy(reader);
    free(audio);
    SDL_CloseIO(pcm);
    mano_encoder_destroy(encoder);
    (void)opened;
    return 0;
}

mano_video_encoder_worker_t *mano_video_encoder_worker_create(void) {
    mano_video_encoder_worker_t *worker = calloc(1U, sizeof(*worker));

    if (worker == NULL) {
        return NULL;
    }

    worker->mutex = SDL_CreateMutex();
    worker->wake = SDL_CreateCondition();

    if (worker->mutex == NULL || worker->wake == NULL) {
        SDL_DestroyCondition(worker->wake);
        SDL_DestroyMutex(worker->mutex);
        free(worker);
        return NULL;
    }

    return worker;
}

void mano_video_encoder_worker_destroy(mano_video_encoder_worker_t *worker) {
    if (worker == NULL) {
        return;
    }

    mano_video_encoder_worker_cancel(worker);
    SDL_DestroyCondition(worker->wake);
    SDL_DestroyMutex(worker->mutex);
    free(worker->path);
    free(worker->pcm_path);
    free(worker);
}

bool mano_video_encoder_worker_start(
    mano_video_encoder_worker_t *worker,
    const mano_video_encode_settings_t *settings) {
    if (worker == NULL || settings == NULL || settings->path == NULL ||
        settings->pcm_path == NULL) {
        return false;
    }

    free(worker->path);
    free(worker->pcm_path);
    worker->path = NULL;
    worker->pcm_path = NULL;

    if (mano_play_set_text(&worker->path, settings->path,
                           strlen(settings->path)) != MANO_OK ||
        mano_play_set_text(&worker->pcm_path, settings->pcm_path,
                           strlen(settings->pcm_path)) != MANO_OK) {
        return false;
    }

    worker->width = settings->width;
    worker->height = settings->height;
    worker->frame_rate = settings->frame_rate;
    atomic_store(&worker->finished, false);
    atomic_store(&worker->failed, false);
    atomic_store(&worker->unsupported, false);
    atomic_store(&worker->encoded, 0U);
    atomic_store(&worker->error, MANO_ENCODER_FAILURE_NONE);

    SDL_LockMutex(worker->mutex);
    worker->cancel_requested = false;
    worker->finish_requested = false;
    clear_queue(worker);
    SDL_UnlockMutex(worker->mutex);

    worker->thread =
        SDL_CreateThread(worker_run, "mano-export-encoder", worker);

    if (worker->thread == NULL) {
        atomic_store(&worker->finished, true);
        atomic_store(&worker->failed, true);
        atomic_store(&worker->error, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return false;
    }

    return true;
}

bool mano_video_encoder_worker_can_push(
    const mano_video_encoder_worker_t *worker) {
    if (worker == NULL || atomic_load(&worker->finished) ||
        atomic_load(&worker->failed)) {
        return false;
    }

    SDL_LockMutex(worker->mutex);

    const bool open = !worker->cancel_requested && !worker->finish_requested &&
                      worker->queue_count < QUEUE_LIMIT;

    SDL_UnlockMutex(worker->mutex);
    return open;
}

bool mano_video_encoder_worker_push(mano_video_encoder_worker_t *worker,
                                    const uint8_t *rgba, size_t size) {
    if (worker == NULL || rgba == NULL) {
        return false;
    }

    SDL_LockMutex(worker->mutex);

    if (worker->cancel_requested || worker->finish_requested ||
        worker->queue_count >= QUEUE_LIMIT) {
        SDL_UnlockMutex(worker->mutex);
        return false;
    }

    worker->queue[worker->queue_tail] = rgba;
    worker->queue_size[worker->queue_tail] = size;
    worker->queue_tail = (worker->queue_tail + 1U) % QUEUE_LIMIT;
    ++worker->queue_count;
    SDL_SignalCondition(worker->wake);
    SDL_UnlockMutex(worker->mutex);
    return true;
}

void mano_video_encoder_worker_finish(mano_video_encoder_worker_t *worker) {
    if (worker == NULL) {
        return;
    }

    SDL_LockMutex(worker->mutex);
    worker->finish_requested = true;
    SDL_BroadcastCondition(worker->wake);
    SDL_UnlockMutex(worker->mutex);
}

void mano_video_encoder_worker_cancel(mano_video_encoder_worker_t *worker) {
    if (worker == NULL) {
        return;
    }

    SDL_LockMutex(worker->mutex);

    if (worker->cancel_requested) {
        SDL_UnlockMutex(worker->mutex);
        return;
    }

    worker->cancel_requested = true;
    worker->finish_requested = true;
    clear_queue(worker);
    SDL_BroadcastCondition(worker->wake);
    SDL_UnlockMutex(worker->mutex);

    if (worker->thread != NULL) {
        SDL_WaitThread(worker->thread, NULL);
        worker->thread = NULL;
    }
}

bool mano_video_encoder_worker_finished(
    const mano_video_encoder_worker_t *worker) {
    return worker != NULL && atomic_load(&worker->finished);
}

bool mano_video_encoder_worker_failed(
    const mano_video_encoder_worker_t *worker) {
    return worker != NULL && atomic_load(&worker->failed);
}

bool mano_video_encoder_worker_unsupported(
    const mano_video_encoder_worker_t *worker) {
    return worker != NULL && atomic_load(&worker->unsupported);
}

mano_encoder_failure_t
mano_video_encoder_worker_error(const mano_video_encoder_worker_t *worker) {
    return worker != NULL ? (mano_encoder_failure_t)atomic_load(&worker->error)
                          : MANO_ENCODER_FAILURE_NONE;
}

size_t
mano_video_encoder_worker_encoded(const mano_video_encoder_worker_t *worker) {
    return worker != NULL ? atomic_load(&worker->encoded) : 0U;
}
