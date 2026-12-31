#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/server_voice.h"

/// Milliseconds a failed probe waits before retrying, so one unreadable file
/// cannot stall the playlist forever while probes that only run long do not
/// spam the decode path.
#define MANO_MUSIC_PROBE_RETRY_MS 250ULL

/// Job context for one background length probe. The aggregate data receives
/// the result; the pool owns the job while it runs and is joined before the
/// server releases `data`, so borrowing it for the call is safe.
typedef struct mano_music_probe_job {
    mano_server_data_t *data;
    char *path;
    size_t path_size;
    uint32_t token;
} mano_music_probe_job_t;

static void music_probe_run(void *context) {
    mano_music_probe_job_t *job = (mano_music_probe_job_t *)context;
    mano_server_data_t *data = job->data;

    // A probe that failed to compute reads as the zero length an unreadable
    // file already yields.
    const double seconds =
        mano_audio_music_length_seconds(job->path, job->path_size);

    const uint32_t milliseconds =
        seconds > 0.0 ? (uint32_t)(seconds * 1000.0 + 0.5) : 0U;

    // Only the probe whose token the publisher still wants may answer; a
    // cancelled request leaves the field for whoever re-armed it.
    uint32_t expected = MANO_MUSIC_PROBE_OPEN;

    if (atomic_compare_exchange_strong(&data->music_probe_result, &expected,
                                       milliseconds)) {
        atomic_store(&data->music_probe_token, job->token);
    }

    free(job->path);
    free(job);
}

static void music_probe_request(mano_server_state_t *state,
                                mano_server_data_t *data, size_t index) {
    mano_task_pool_t *pool =
        (mano_task_pool_t *)mano_server_state_probe_pool(state);

    if (pool == NULL || index >= data->music_count) {
        return;
    }

    mano_music_probe_job_t *job = malloc(sizeof(*job));

    if (job == NULL) {
        return;
    }

    const size_t path_size = strlen(data->music_paths[index]);
    job->path = malloc(path_size + 1U);

    if (job->path == NULL) {
        free(job);
        return;
    }

    memcpy(job->path, data->music_paths[index], path_size + 1U);
    job->path_size = path_size;
    job->data = data;
    job->token = data->music_probe_token + 1U;
    data->music_probe_token = job->token;

    atomic_store(&data->music_probe_result, MANO_MUSIC_PROBE_OPEN);
    data->music_length_ms = 0U;
    data->music_started_ticks = 0U;

    (void)mano_task_pool_submit(pool,
                                (mano_task_pool_job_t){music_probe_run, job},
                                (mano_task_pool_job_t){NULL, NULL});
}

void mano_server_music_publish(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    mano_message_global_music_t message;
    memset(&message, 0, sizeof(message));
    message.index = data->global_music_index;
    message.reserved = 0U;

    (void)mano_server_state_send(state, 0U, MANO_MSG_GLOBAL_MUSIC, &message,
                                 sizeof(message), true);
}

void mano_server_music_start(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    data->global_music_index = 0U;
    data->music_paused = false;
    mano_server_music_publish(state);

    if (data->music_count != 0U) {
        music_probe_request(state, data, 0U);
    }
}

void mano_server_music_pause_for_script(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    data->music_paused = true;
    data->playback.resume_music = data->global_music_index;
    data->global_music_index = MANO_NO_MUSIC_INDEX;
    mano_server_music_publish(state);
}

void mano_server_music_resume(mano_server_state_t *state, uint32_t index) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data->music_count == 0U || index >= data->music_count) {
        data->global_music_index = MANO_NO_MUSIC_INDEX;
        mano_server_music_publish(state);
        return;
    }

    data->music_paused = false;
    data->global_music_index = index;
    mano_server_music_publish(state);
    music_probe_request(state, data, index);
}

void mano_server_music_update(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data->music_count == 0U || data->room == NULL || !data->room_open) {
        return;
    }

    /* A paused room waits for the script playback to hand the music back; the
       ordinal travels through `playback.resume_music`. */
    if (data->music_paused || data->global_music_index == MANO_NO_MUSIC_INDEX) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    /* The host owns the timing so every client plays the same track at the
       same ordinal: the clock starts once the background probe answered with
       the track's real length. */
    if (data->music_length_ms == 0U) {
        // A lost or failed probe (zero result) retries on a short cadence.
        if (atomic_load(&data->music_probe_result) == 0U) {
            if (data->music_started_ticks != 0U &&
                now - data->music_started_ticks >= MANO_MUSIC_PROBE_RETRY_MS) {
                data->music_started_ticks = now;
                music_probe_request(state, data, data->global_music_index);
            } else if (data->music_started_ticks == 0U) {
                data->music_started_ticks = now;
            }
        }

        return;
    }

    if (now - data->music_started_ticks < data->music_length_ms) {
        return;
    }

    data->global_music_index =
        (data->global_music_index + 1U) % (uint32_t)data->music_count;

    mano_server_music_publish(state);
    music_probe_request(state, data, data->global_music_index);
}

void mano_server_music_playlist(const mano_server_data_t *data, uint32_t *out,
                                size_t capacity, size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0U;
    }

    if (data == NULL || out == NULL || out_count == NULL) {
        return;
    }

    const size_t count =
        data->music_count < capacity ? data->music_count : capacity;

    for (size_t index = 0U; index < count; ++index) {
        out[index] = data->global_music_index;
    }

    *out_count = count;
}
