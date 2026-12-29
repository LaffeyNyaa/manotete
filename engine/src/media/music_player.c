#include "manotete/engine/media/music_player.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/audio_music.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/audio_state.h"
#include "manotete/engine/media/state_guard.h"

typedef struct music_player_stereo_frame {
    float left;
    float right;
} music_player_stereo_frame;

typedef struct music_player_playback {
    mano_music_ring_t *stream;
    char *path;
    size_t path_size;
    double position;
    float source_gain;
    bool finished;
} music_player_playback;

typedef struct music_player_request {
    mano_music_ring_t *stream;
    char *path;
    size_t path_size;
    float source_gain;
    float fade_seconds;
} music_player_request;

typedef struct music_player_fade {
    float gain;
    float target;
    float step;
} music_player_fade;

typedef enum music_player_action {
    MUSIC_PLAYER_ACTION_KEEP = 0,
    MUSIC_PLAYER_ACTION_RESUME,
    MUSIC_PLAYER_ACTION_SWITCH
} music_player_action;

typedef struct music_player_decode_job {
    mano_music_ring_t *ring;
    char *path;
    size_t path_size;
    bool mp3;
} music_player_decode_job;

struct mano_music_player {
    SDL_Mutex *lock;
    music_player_playback music;
    music_player_request music_next;
    music_player_fade music_envelope;
    float volume;
    bool music_stopping;
    atomic_bool music_end_flag;
    atomic_bool music_fail_flag;
    mano_background_task_set_t *music_decoders;
};

// Copies `path` into a NUL-terminated block the caller releases with `free`;
// `out_size` receives the byte length without the terminator.
static char *music_player_copy_path(const char *path, size_t path_size,
                                    size_t *out_size) {
    if (path == NULL || path_size == SIZE_MAX) {
        return NULL;
    }

    char *copy = malloc(path_size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (path_size > 0U) {
        memcpy(copy, path, path_size);
    }

    copy[path_size] = '\0';
    *out_size = path_size;
    return copy;
}

static bool music_player_path_equals(const char *track_path, size_t track_size,
                                     const char *path, size_t path_size) {
    if (track_path == NULL || track_size != path_size) {
        return false;
    }

    return track_size == 0U || memcmp(track_path, path, track_size) == 0;
}

// Defaults of an empty `music_request`, matching the C++ member initializers.
static void music_player_request_defaults(music_player_request *request) {
    request->stream = NULL;
    request->path = NULL;
    request->path_size = 0U;
    request->source_gain = 1.0F;
    request->fade_seconds = MANO_MUSIC_FADE_SECONDS;
}

static void music_player_request_dispose(music_player_request *request) {
    if (request->stream != NULL) {
        mano_music_ring_release(request->stream);
    }

    free(request->path);
    music_player_request_defaults(request);
}

static void music_player_drop_request(mano_music_player_t *player) {
    if (player->music_next.stream != NULL) {
        mano_music_ring_set_cancel(player->music_next.stream, true);
    }

    music_player_request_dispose(&player->music_next);
}

static void music_player_release_music(mano_music_player_t *player) {
    if (player->music.stream != NULL) {
        mano_music_ring_set_cancel(player->music.stream, true);
        mano_music_ring_release(player->music.stream);
    }

    free(player->music.path);
    player->music.stream = NULL;
    player->music.path = NULL;
    player->music.path_size = 0U;
    player->music.position = 0.0;
    player->music.source_gain = 1.0F;
    player->music.finished = false;
}

static void music_player_start_music(mano_music_player_t *player,
                                     music_player_request *request);

static void music_player_set_fade(mano_music_player_t *player, float from_gain,
                                  float to_gain, float seconds) {
    const float distance =
        to_gain - from_gain >= 0.0F ? to_gain - from_gain : from_gain - to_gain;

    player->music_envelope.gain = from_gain;
    player->music_envelope.target = to_gain;

    player->music_envelope.step =
        seconds > 0.0F ? distance / (seconds * (float)MANO_AUDIO_RATE)
                       : distance;
}

static void music_player_fade_current_to(mano_music_player_t *player,
                                         float to_gain, float seconds) {
    music_player_set_fade(player, player->music_envelope.gain, to_gain,
                          seconds);
}

static float music_player_next_fade_gain(mano_music_player_t *player) {
    const float gain = player->music_envelope.gain;

    if (gain < player->music_envelope.target) {
        const float next = gain + player->music_envelope.step;

        player->music_envelope.gain = next < player->music_envelope.target
                                          ? next
                                          : player->music_envelope.target;
    } else {
        const float next = gain - player->music_envelope.step;

        player->music_envelope.gain = next > player->music_envelope.target
                                          ? next
                                          : player->music_envelope.target;
    }

    return gain;
}

static void music_player_clear_flags(mano_music_player_t *player) {
    atomic_store_explicit(&player->music_end_flag, false, memory_order_relaxed);

    atomic_store_explicit(&player->music_fail_flag, false,
                          memory_order_relaxed);
}

static void music_player_decode_run(void *context) {
    music_player_decode_job *job = context;

    if (job->mp3) {
        mano_audio_codec_stream_mp3_music(job->ring, job->path, job->path_size);
    } else {
        mano_audio_codec_stream_ogg_music(job->ring, job->path, job->path_size);
    }

    mano_music_ring_release(job->ring);
    free(job->path);
    free(job);
}

// Starts the decode worker of `stream`; on failure the ring is marked failed
// and ended, matching the C++ behaviour of a refused thread start.
static bool music_player_start_decoder(mano_music_player_t *player,
                                       mano_music_ring_t *stream,
                                       const char *path, size_t path_size) {
    music_player_decode_job *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return false;
    }

    job->path = music_player_copy_path(path, path_size, &job->path_size);

    if (job->path == NULL) {
        free(job);
        return false;
    }

    job->ring = stream;
    mano_music_ring_retain(stream);

    job->mp3 = mano_audio_format_probe_detect(path, path_size) ==
               MANO_AUDIO_FORMAT_MP3;

    const mano_background_task_t task = {music_player_decode_run, job};

    if (mano_background_task_set_start(player->music_decoders, task) !=
        MANO_OK) {
        mano_music_ring_release(stream);
        free(job->path);
        free(job);
        return false;
    }

    return true;
}

static void music_player_mark_decoder_failed(mano_music_ring_t *stream) {
    mano_music_ring_set_failed(stream, true);
    mano_music_ring_set_ended(stream, true);
}

static bool music_player_interrupted(const mano_music_player_t *player) {
    return player->music_next.stream != NULL || player->music_stopping;
}

static bool music_player_silent(const mano_music_player_t *player) {
    if (player->music.stream == NULL || player->music.finished ||
        mano_music_ring_failed(player->music.stream)) {
        return true;
    }

    return player->music_envelope.target <= 0.0F &&
           player->music_envelope.gain <= 0.0F;
}

static void music_player_start_music(mano_music_player_t *player,
                                     music_player_request *request) {
    music_player_release_music(player);

    player->music.stream = request->stream;
    player->music.path = request->path;
    player->music.path_size = request->path_size;
    player->music.source_gain = request->source_gain;

    request->stream = NULL;
    request->path = NULL;
    request->path_size = 0U;

    music_player_set_fade(player, 0.0F, 1.0F, request->fade_seconds);
}

static mano_status_t music_player_launch(mano_music_player_t *player,
                                         const char *path, size_t path_size,
                                         float gain, bool loop,
                                         float fade_seconds,
                                         music_player_request *out) {
    music_player_request_defaults(out);

    out->path = music_player_copy_path(path, path_size, &out->path_size);

    if (out->path == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_music_ring_t *stream = mano_music_ring_create(MANO_MUSIC_RING_FRAMES);

    if (stream == NULL) {
        music_player_request_dispose(out);
        return MANO_ERR_ALLOC;
    }

    mano_music_ring_set_loop(stream, loop);

    if (!music_player_start_decoder(player, stream, path, path_size)) {
        music_player_mark_decoder_failed(stream);
        mano_music_ring_release(stream);
        music_player_request_dispose(out);
        return MANO_ERR_STATE;
    }

    out->stream = stream;
    out->source_gain = gain;
    out->fade_seconds = fade_seconds;
    return MANO_OK;
}

static music_player_stereo_frame
music_player_sample_ring(const mano_music_ring_t *ring, uint64_t frame,
                         double fraction, uint64_t available) {
    float values[2];

    for (size_t channel = 0U; channel < 2U; ++channel) {
        const float first = mano_music_ring_sample(ring, frame, channel);

        const float second =
            frame + 1U < available
                ? mano_music_ring_sample(ring, frame + 1U, channel)
                : first;

        const float weight = (float)fraction;

        values[channel] = (first * (1.0F - weight)) + (second * weight);
    }

    const music_player_stereo_frame result = {values[0], values[1]};
    return result;
}

static bool music_player_same_track(const char *track_path, size_t track_size,
                                    const mano_music_ring_t *ring,
                                    const char *path, size_t path_size,
                                    bool loop) {
    return music_player_path_equals(track_path, track_size, path, path_size) &&
           mano_music_ring_loop(ring) == loop;
}

static bool music_player_advance_transition(mano_music_player_t *player) {
    if (!music_player_interrupted(player) || !music_player_silent(player)) {
        return false;
    }

    music_player_request request = player->music_next;
    music_player_request_defaults(&player->music_next);

    music_player_release_music(player);
    player->music_stopping = false;

    if (request.stream != NULL) {
        music_player_start_music(player, &request);
        return true;
    }

    player->music_envelope.gain = 0.0F;
    player->music_envelope.target = 0.0F;
    player->music_envelope.step = 0.0F;
    return true;
}

static size_t music_player_mix_block(mano_music_player_t *player, float *block,
                                     size_t count) {
    mano_music_ring_t *ring = player->music.stream;

    if (ring == NULL || player->music.finished) {
        return 0U;
    }

    if (mano_music_ring_failed(ring)) {
        player->music.finished = true;

        if (player->music_envelope.target > 0.0F) {
            atomic_store_explicit(&player->music_fail_flag, true,
                                  memory_order_relaxed);
        }

        return 0U;
    }

    const int source_rate = mano_music_ring_sample_rate(ring);

    if (source_rate <= 0) {
        return 0U;
    }

    const float base_gain = mano_audio_pcm_music_playback_gain(
        player->music.source_gain, player->volume);

    const double ratio = (double)source_rate / (double)MANO_AUDIO_RATE;

    const uint64_t first = mano_music_ring_read(ring);
    uint64_t last = first;
    size_t frame = 0U;

    while (frame < count) {
        const uint64_t source_frame = (uint64_t)player->music.position;
        const uint64_t available = mano_music_ring_write_position(ring);
        const double fraction = player->music.position - (double)source_frame;

        if (source_frame < first || source_frame >= available ||
            (fraction > 0.0 && source_frame + 1U >= available &&
             !mano_music_ring_ended(ring))) {
            break;
        }

        const music_player_stereo_frame value =
            music_player_sample_ring(ring, source_frame, fraction, available);

        const float gain = base_gain * music_player_next_fade_gain(player);
        const size_t base = frame * (size_t)MANO_AUDIO_CHANNELS;

        block[base] += value.left * gain;
        block[base + 1U] += value.right * gain;

        player->music.position += ratio;
        last = source_frame;
        ++frame;
    }

    if (last > first) {
        mano_music_ring_set_read(ring, last);
    }

    if (frame < count && mano_music_ring_ended(ring) &&
        (uint64_t)player->music.position + 1U >=
            mano_music_ring_write_position(ring)) {
        player->music.finished = true;

        if (player->music_envelope.target > 0.0F) {
            if (mano_music_ring_failed(ring)) {
                atomic_store_explicit(&player->music_fail_flag, true,
                                      memory_order_relaxed);
            } else {
                atomic_store_explicit(&player->music_end_flag, true,
                                      memory_order_relaxed);
            }
        }
    }

    return frame;
}

mano_status_t mano_music_player_create(SDL_Mutex *mutex,
                                       mano_music_player_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_music_player_t *player = calloc(1U, sizeof(*player));

    if (player == NULL) {
        return MANO_ERR_ALLOC;
    }

    player->lock = mutex;
    player->volume = 0.05F;
    player->music.source_gain = 1.0F;
    music_player_request_defaults(&player->music_next);
    atomic_init(&player->music_end_flag, false);
    atomic_init(&player->music_fail_flag, false);

    const mano_status_t created =
        mano_background_task_set_create(&player->music_decoders);

    if (created != MANO_OK) {
        free(player);
        return created;
    }

    *out = player;
    return MANO_OK;
}

void mano_music_player_destroy(mano_music_player_t *player) {
    if (player == NULL) {
        return;
    }

    mano_music_player_join_decoders(player);
    mano_background_task_set_destroy(player->music_decoders);

    if (player->music.stream != NULL) {
        mano_music_ring_release(player->music.stream);
    }

    free(player->music.path);

    if (player->music_next.stream != NULL) {
        mano_music_ring_release(player->music_next.stream);
    }

    free(player->music_next.path);
    free(player);
}

mano_status_t mano_music_player_play(mano_music_player_t *player,
                                     const char *path, size_t path_size,
                                     float gain, bool loop,
                                     float fade_seconds) {
    if (player == NULL || path == NULL || path_size == 0U) {
        return MANO_ERR_INVALID;
    }

    music_player_action action = MUSIC_PLAYER_ACTION_SWITCH;

    {
        mano_state_guard_t guard = mano_state_guard_enter(player->lock);

        const bool matches_current =
            player->music.stream != NULL &&
            music_player_same_track(player->music.path, player->music.path_size,
                                    player->music.stream, path, path_size,
                                    loop);

        const bool matches_next =
            player->music_next.stream != NULL &&
            music_player_same_track(
                player->music_next.path, player->music_next.path_size,
                player->music_next.stream, path, path_size, loop);

        const bool interrupted = music_player_interrupted(player);
        const bool drained = player->music.finished;

        if (matches_next || (matches_current && !interrupted && !drained)) {
            action = MUSIC_PLAYER_ACTION_KEEP;
        } else if (matches_current && !music_player_silent(player)) {
            action = MUSIC_PLAYER_ACTION_RESUME;
        }

        if (action == MUSIC_PLAYER_ACTION_RESUME) {
            music_player_drop_request(player);
            player->music_stopping = false;
            music_player_fade_current_to(player, 1.0F, fade_seconds);
            music_player_clear_flags(player);
        }

        mano_state_guard_leave(&guard);
    }

    if (action != MUSIC_PLAYER_ACTION_SWITCH) {
        return MANO_OK;
    }

    music_player_request request;

    const mano_status_t launched = music_player_launch(
        player, path, path_size, gain, loop, fade_seconds, &request);

    if (launched != MANO_OK) {
        return launched;
    }

    {
        mano_state_guard_t guard = mano_state_guard_enter(player->lock);

        music_player_drop_request(player);
        music_player_clear_flags(player);
        player->music_stopping = false;

        if (music_player_silent(player) || fade_seconds <= 0.0F) {
            music_player_release_music(player);
            music_player_start_music(player, &request);
        } else {
            player->music_next = request;
            music_player_fade_current_to(player, 0.0F, fade_seconds);
        }

        mano_state_guard_leave(&guard);
    }

    return MANO_OK;
}

void mano_music_player_stop(mano_music_player_t *player, float fade_seconds) {
    if (player == NULL) {
        return;
    }

    mano_state_guard_t guard = mano_state_guard_enter(player->lock);

    music_player_drop_request(player);
    music_player_clear_flags(player);

    if (music_player_silent(player) || fade_seconds <= 0.0F) {
        music_player_release_music(player);
        player->music_stopping = false;
        player->music_envelope.gain = 0.0F;
        player->music_envelope.target = 0.0F;
        player->music_envelope.step = 0.0F;
    } else {
        player->music_stopping = true;
        music_player_fade_current_to(player, 0.0F, fade_seconds);
    }

    mano_state_guard_leave(&guard);
}

mano_status_t mano_music_player_set_loop(mano_music_player_t *player,
                                         bool loop) {
    if (player == NULL) {
        return MANO_ERR_INVALID;
    }

    char *path_copy = NULL;
    size_t path_size = 0U;
    float gain = 1.0F;
    bool restart = false;
    bool path_failed = false;

    {
        mano_state_guard_t guard = mano_state_guard_enter(player->lock);

        if (player->music.stream != NULL) {
            mano_music_ring_set_loop(player->music.stream, loop);
        }

        if (player->music_next.stream != NULL) {
            mano_music_ring_set_loop(player->music_next.stream, loop);
        }

        restart = loop && player->music.stream != NULL &&
                  player->music.path != NULL && player->music.path_size > 0U &&
                  player->music_next.stream == NULL &&
                  !mano_music_ring_failed(player->music.stream) &&
                  (player->music.finished ||
                   mano_music_ring_ended(player->music.stream));

        if (restart) {
            path_copy = music_player_copy_path(
                player->music.path, player->music.path_size, &path_size);

            gain = player->music.source_gain;

            if (path_copy == NULL) {
                path_failed = true;
            }
        }

        mano_state_guard_leave(&guard);
    }

    if (path_failed) {
        return MANO_ERR_ALLOC;
    }

    if (!restart) {
        return MANO_OK;
    }

    music_player_request request;

    const mano_status_t launched =
        music_player_launch(player, path_copy, path_size, gain, true,
                            MANO_MUSIC_FADE_SECONDS, &request);

    free(path_copy);

    if (launched != MANO_OK) {
        return launched;
    }

    {
        mano_state_guard_t guard = mano_state_guard_enter(player->lock);

        music_player_clear_flags(player);
        player->music_stopping = false;

        player->music_next = request;
        music_player_fade_current_to(player, 0.0F, MANO_MUSIC_FADE_SECONDS);

        mano_state_guard_leave(&guard);
    }

    return MANO_OK;
}

void mano_music_player_set_volume(mano_music_player_t *player, float volume) {
    if (player == NULL) {
        return;
    }

    mano_state_guard_t guard = mano_state_guard_enter(player->lock);

    player->volume = SDL_clamp(volume, 0.0F, 1.0F);

    mano_state_guard_leave(&guard);
}

void mano_music_player_mix(mano_music_player_t *player, float *buffer,
                           size_t frames) {
    if (player == NULL || buffer == NULL) {
        return;
    }

    const size_t channels = (size_t)MANO_AUDIO_CHANNELS;
    size_t offset = 0U;

    while (offset < frames) {
        offset += music_player_mix_block(player, buffer + (offset * channels),
                                         frames - offset);

        if (!music_player_advance_transition(player)) {
            break;
        }
    }
}

bool mano_music_player_active(const mano_music_player_t *player) {
    if (player == NULL) {
        return false;
    }

    mano_state_guard_t guard = mano_state_guard_enter(player->lock);

    const bool active =
        !player->music_stopping &&
        (player->music_next.stream != NULL ||
         (player->music.stream != NULL && !player->music.finished));

    mano_state_guard_leave(&guard);
    return active;
}

bool mano_music_player_take_ended(mano_music_player_t *player) {
    if (player == NULL) {
        return false;
    }

    return atomic_exchange_explicit(&player->music_end_flag, false,
                                    memory_order_acq_rel);
}

bool mano_music_player_take_failed(mano_music_player_t *player) {
    if (player == NULL) {
        return false;
    }

    return atomic_exchange_explicit(&player->music_fail_flag, false,
                                    memory_order_acq_rel);
}

void mano_music_player_join_decoders(mano_music_player_t *player) {
    if (player != NULL) {
        mano_background_task_set_join_all(player->music_decoders);
    }
}
