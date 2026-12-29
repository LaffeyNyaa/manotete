#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/media/audio_codec.h"

// dr_mp3's implementation lives in `mp3_decoder.c`; this file only needs its
// declarations for the streaming path.
#define DR_MP3_NO_STDIO

#include <dr_mp3/dr_mp3.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_music.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/audio_result_types.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/mp3_decoder.h"
#include "manotete/engine/media/stereo_clip.h"
#include "manotete/engine/platform/file_io.h"

#define MANO_AUDIO_MP3_STEREO_CHANNELS 2U
#define MANO_AUDIO_MP3_STREAM_CHUNK_FRAMES 1024U

// Resamples interleaved stereo `samples` in place and updates `rate`.
static mano_status_t mp3_resample_stereo(float **samples, size_t *count,
                                         int *rate, int target_rate) {
    if (target_rate <= 0 || *rate == target_rate) {
        return MANO_OK;
    }

    float *resampled = NULL;
    size_t resampled_count = 0U;

    const mano_status_t status = mano_audio_pcm_resample_interleaved(
        *samples, *count, MANO_AUDIO_MP3_STEREO_CHANNELS, *rate, target_rate,
        &resampled, &resampled_count);

    if (status != MANO_OK) {
        return status;
    }

    free(*samples);
    *samples = resampled;
    *count = resampled_count;
    *rate = target_rate;
    return MANO_OK;
}

// Downmixes an interleaved stereo block into a new mono block.
static mano_status_t mp3_downmix(const float *samples, size_t count,
                                 float **out, size_t *out_count) {
    const size_t frames = count / MANO_AUDIO_MP3_STEREO_CHANNELS;

    *out = NULL;
    *out_count = 0U;

    if (frames == 0U) {
        return MANO_OK;
    }

    if (frames > (SIZE_MAX / sizeof(float))) {
        return MANO_ERR_RANGE;
    }

    float *mono = malloc(frames * sizeof(float));

    if (mono == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_audio_pcm_downmix_stereo(samples, count, mono);
    *out = mono;
    *out_count = frames;
    return MANO_OK;
}

mano_clip_result_t mano_audio_codec_decode_mp3(const char *path,
                                               size_t path_size,
                                               int target_rate) {
    mano_clip_result_t result = {MANO_OK, NULL};

    mano_mp3_frames_t frames = {NULL, 0U, 0};

    const mano_status_t decoded =
        mano_mp3_decoder_decode_frames(path, path_size, &frames);

    if (decoded != MANO_OK) {
        result.status = decoded;
        return result;
    }

    float *samples = frames.samples;
    size_t count = frames.frame_count * MANO_AUDIO_MP3_STEREO_CHANNELS;
    int rate = frames.rate;

    const mano_status_t resampled =
        mp3_resample_stereo(&samples, &count, &rate, target_rate);

    if (resampled != MANO_OK) {
        free(samples);
        result.status = resampled;
        return result;
    }

    float *mono = NULL;
    size_t mono_count = 0U;

    const mano_status_t mixed = mp3_downmix(samples, count, &mono, &mono_count);

    free(samples);

    if (mixed != MANO_OK) {
        result.status = mixed;
        return result;
    }

    mano_clip_t *clip = NULL;

    const mano_status_t created =
        mano_clip_create_copy(mono, mono_count, rate, &clip);

    free(mono);

    if (created != MANO_OK) {
        result.status = created;
        return result;
    }

    result.value = clip;
    return result;
}

void mano_audio_codec_stream_mp3_music(mano_music_ring_t *ring,
                                       const char *path, size_t path_size) {
    if (ring == NULL) {
        return;
    }

    const mano_bytes_result_t loaded = mano_file_io_read(path, path_size);

    if (loaded.status != MANO_OK || loaded.size == 0U || loaded.data == NULL) {
        free(loaded.data);
        mano_music_ring_fail(ring);
        return;
    }

    const size_t size = loaded.size;
    const uint8_t *bytes = loaded.data;

    drmp3 source;

    if (drmp3_init_memory(&source, bytes, size, NULL) == 0) {
        free(loaded.data);
        mano_music_ring_fail(ring);
        return;
    }

    if (source.sampleRate == 0U || source.channels == 0U) {
        drmp3_uninit(&source);
        free(loaded.data);
        mano_music_ring_fail(ring);
        return;
    }

    mano_music_ring_set_sample_rate(ring, (int)source.sampleRate);

    const size_t channels = (size_t)source.channels;
    const size_t right = channels > 1U ? 1U : 0U;
    const size_t chunk_frames = MANO_AUDIO_MP3_STREAM_CHUNK_FRAMES;

    float *chunk = NULL;
    float *interleaved = NULL;

    if (chunk_frames <= (SIZE_MAX / sizeof(float)) / channels &&
        chunk_frames <=
            (SIZE_MAX / sizeof(float)) / MANO_AUDIO_MP3_STEREO_CHANNELS) {
        chunk = malloc(chunk_frames * channels * sizeof(float));

        interleaved = malloc(chunk_frames * MANO_AUDIO_MP3_STEREO_CHANNELS *
                             sizeof(float));
    }

    if (chunk == NULL || interleaved == NULL) {
        free(chunk);
        free(interleaved);
        drmp3_uninit(&source);
        free(loaded.data);
        mano_music_ring_fail(ring);
        return;
    }

    uint64_t write = 0U;

    while (!mano_music_ring_cancel(ring)) {
        const size_t got = (size_t)drmp3_read_pcm_frames_f32(
            &source, (drmp3_uint64)chunk_frames, chunk);

        if (got == 0U) {
            if (mano_music_ring_loop(ring)) {
                if (drmp3_seek_to_pcm_frame(&source, 0) == 0) {
                    mano_music_ring_fail(ring);
                    break;
                }

                continue;
            }

            mano_music_ring_end(ring);
            break;
        }

        for (size_t frame = 0U; frame < got; ++frame) {
            const size_t base = frame * channels;
            const size_t target = frame * MANO_AUDIO_MP3_STEREO_CHANNELS;

            interleaved[target] = chunk[base];
            interleaved[target + 1U] = chunk[base + right];
        }

        write = mano_music_ring_write(ring, interleaved, got, write);

        if (mano_music_ring_cancel(ring)) {
            break;
        }
    }

    free(interleaved);
    free(chunk);
    drmp3_uninit(&source);
    free(loaded.data);
}

mano_stereo_clip_result_t mano_audio_decode_mp3_stereo(const char *path,
                                                       size_t path_size,
                                                       int sample_rate) {
    mano_stereo_clip_result_t result = {MANO_OK, NULL};

    mano_mp3_frames_t frames = {NULL, 0U, 0};

    const mano_status_t decoded =
        mano_mp3_decoder_decode_frames(path, path_size, &frames);

    if (decoded != MANO_OK) {
        result.status = decoded;
        return result;
    }

    float *samples = frames.samples;
    size_t count = frames.frame_count * MANO_AUDIO_MP3_STEREO_CHANNELS;
    int rate = frames.rate;

    const mano_status_t resampled =
        mp3_resample_stereo(&samples, &count, &rate, sample_rate);

    if (resampled != MANO_OK) {
        free(samples);
        result.status = resampled;
        return result;
    }

    mano_stereo_clip_t *clip = NULL;

    const mano_status_t created =
        mano_stereo_clip_create_copy(samples, count, rate, &clip);

    free(samples);

    if (created != MANO_OK) {
        result.status = created;
        return result;
    }

    result.value = clip;
    return result;
}
