#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/audio_codec.h"
#include "manotete/engine/media/audio_format.h"
#include "manotete/engine/media/audio_music.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/audio_result_types.h"
#include "manotete/engine/media/audio_types.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/ogg_encoder.h"
#include "manotete/engine/media/ogg_reader.h"
#include "manotete/engine/media/ogg_stream.h"
#include "manotete/engine/media/stereo_clip.h"

#define MANO_AUDIO_OGG_STREAM_FRAMES 1024
#define MANO_AUDIO_OGG_STEREO_CHANNELS 2U

mano_stereo_clip_result_t mano_audio_decode_ogg_stereo(const char *path,
                                                       size_t path_size,
                                                       int sample_rate) {
    return mano_ogg_reader_decode_stereo(path, path_size, sample_rate);
}

mano_audio_float_result_t mano_audio_ogg_loudness_gain(const char *path,
                                                       size_t path_size) {
    return mano_ogg_reader_loudness_gain(path, path_size);
}

double mano_audio_music_length_seconds(const char *path, size_t path_size) {
    if (mano_audio_format_probe_detect(path, path_size) ==
        MANO_AUDIO_FORMAT_MP3) {
        const mano_stereo_clip_result_t result =
            mano_audio_decode_mp3_stereo(path, path_size, 0);

        if (result.status != MANO_OK || result.value == NULL) {
            return 0.0;
        }

        const int rate = mano_stereo_clip_sample_rate(result.value);
        const size_t frames = mano_stereo_clip_frame_count(result.value);

        mano_stereo_clip_destroy(result.value);

        if (rate <= 0 || frames == 0U) {
            return 0.0;
        }

        return (double)frames / (double)rate;
    }

    mano_ogg_stream_t *stream = NULL;

    if (mano_ogg_stream_open(path, path_size, &stream) != MANO_OK) {
        return 0.0;
    }

    const int rate = mano_ogg_stream_sample_rate(stream);

    if (rate <= 0) {
        mano_ogg_stream_destroy(stream);
        return 0.0;
    }

    const int64_t frames = mano_ogg_stream_frame_count(stream);

    mano_ogg_stream_destroy(stream);

    if (frames <= 0) {
        return 0.0;
    }

    return (double)frames / (double)rate;
}

mano_status_t mano_audio_encode_ogg(const char *path, size_t path_size,
                                    const mano_stereo_clip_t *source,
                                    unsigned int serial) {
    return mano_ogg_encoder_encode_file(path, path_size, source, serial);
}

mano_status_t mano_audio_encode_ogg_mono(const char *path, size_t path_size,
                                         const mano_mono_pcm_t *source,
                                         unsigned int serial) {
    return mano_ogg_encoder_encode_mono_file(path, path_size, source, serial);
}

void mano_audio_codec_stream_ogg_music(mano_music_ring_t *ring,
                                       const char *path, size_t path_size) {
    if (ring == NULL) {
        return;
    }

    mano_ogg_stream_t *decoded = NULL;

    if (mano_ogg_stream_open(path, path_size, &decoded) != MANO_OK) {
        mano_music_ring_fail(ring);
        return;
    }

    const int channels = mano_ogg_stream_channels(decoded);
    const int rate = mano_ogg_stream_sample_rate(decoded);

    if (channels <= 0 || rate <= 0) {
        mano_ogg_stream_destroy(decoded);
        mano_music_ring_fail(ring);
        return;
    }

    mano_music_ring_set_sample_rate(ring, rate);

    const size_t right_channel = channels > 1 ? 1U : 0U;

    float *interleaved = malloc(MANO_AUDIO_OGG_STREAM_FRAMES *
                                MANO_AUDIO_OGG_STEREO_CHANNELS * sizeof(float));

    if (interleaved == NULL) {
        mano_ogg_stream_destroy(decoded);
        mano_music_ring_fail(ring);
        return;
    }

    uint64_t write = 0U;
    float **planes = NULL;

    while (!mano_music_ring_cancel(ring)) {
        const long read = mano_ogg_stream_read(decoded, &planes,
                                               MANO_AUDIO_OGG_STREAM_FRAMES);

        if (read == 0) {
            if (mano_music_ring_loop(ring)) {
                if (!mano_ogg_stream_rewind(decoded)) {
                    mano_music_ring_fail(ring);
                    break;
                }

                continue;
            }

            mano_music_ring_end(ring);
            break;
        }

        if (read < 0 || planes == NULL) {
            mano_music_ring_fail(ring);
            break;
        }

        const size_t count = (size_t)read;
        const float *left = planes[0];
        const float *right = planes[right_channel];

        mano_audio_pcm_interleave_stereo(left, right, count, interleaved);

        write = mano_music_ring_write(ring, interleaved, count, write);

        if (mano_music_ring_cancel(ring)) {
            break;
        }
    }

    free(interleaved);
    mano_ogg_stream_destroy(decoded);
}
