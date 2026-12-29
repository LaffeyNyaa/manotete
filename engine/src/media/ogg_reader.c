#include "manotete/engine/media/ogg_reader.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_pcm.h"
#include "manotete/engine/media/audio_result_types.h"
#include "manotete/engine/media/ogg_stream.h"
#include "manotete/engine/media/stereo_clip.h"

// Upfront sample reservation is capped so a crafted header cannot request an
// arbitrarily large allocation; longer tracks simply grow while decoding.
#define MANO_OGG_READER_MAX_RESERVE_FRAMES (1U << 23U)
#define MANO_OGG_READER_READ_FRAMES 1024
#define MANO_OGG_READER_CHANNELS 2U

typedef void (*ogg_reader_consumer)(const float *left, const float *right,
                                    size_t count, void *user);

typedef struct ogg_reader_stream {
    int rate;
    size_t frames;
} ogg_reader_stream;

static mano_status_t ogg_reader_read_stereo(const char *path, size_t path_size,
                                            size_t *reserve_frames,
                                            ogg_reader_consumer consume,
                                            void *user,
                                            ogg_reader_stream *out) {
    mano_ogg_stream_t *stream = NULL;
    const mano_status_t opened = mano_ogg_stream_open(path, path_size, &stream);

    if (opened != MANO_OK) {
        return opened;
    }

    const int channels = mano_ogg_stream_channels(stream);
    const int rate = mano_ogg_stream_sample_rate(stream);

    if (channels <= 0 || rate <= 0) {
        mano_ogg_stream_destroy(stream);
        return MANO_ERR_PARSE;
    }

    const size_t right_channel = channels > 1 ? 1U : 0U;

    if (reserve_frames != NULL) {
        const int64_t total = mano_ogg_stream_frame_count(stream);

        if (total > 0) {
            const uint64_t clamped =
                (uint64_t)total < (uint64_t)MANO_OGG_READER_MAX_RESERVE_FRAMES
                    ? (uint64_t)total
                    : (uint64_t)MANO_OGG_READER_MAX_RESERVE_FRAMES;

            *reserve_frames = (size_t)clamped;
        }
    }

    size_t frames = 0U;
    float **planes = NULL;

    for (;;) {
        const long read =
            mano_ogg_stream_read(stream, &planes, MANO_OGG_READER_READ_FRAMES);

        if (read == 0) {
            break;
        }

        if (read < 0 || planes == NULL) {
            mano_ogg_stream_destroy(stream);
            return MANO_ERR_PARSE;
        }

        const size_t count = (size_t)read;

        if (frames > SIZE_MAX - count) {
            mano_ogg_stream_destroy(stream);
            return MANO_ERR_RANGE;
        }

        consume(planes[0], planes[right_channel], count, user);
        frames += count;
    }

    mano_ogg_stream_destroy(stream);

    if (frames == 0U) {
        return MANO_ERR_PARSE;
    }

    out->rate = rate;
    out->frames = frames;
    return MANO_OK;
}

typedef struct ogg_reader_buffer {
    float *samples;
    size_t count;
    size_t capacity;
    bool grow_failed;
    size_t *reserve_frames;
} ogg_reader_buffer;

static void ogg_reader_append(const float *left, const float *right,
                              size_t count, void *user) {
    ogg_reader_buffer *buffer = user;

    if (buffer->grow_failed) {
        return;
    }

    if (buffer->reserve_frames != NULL && *buffer->reserve_frames > 0U &&
        buffer->capacity < *buffer->reserve_frames * 2U) {
        const size_t wanted = *buffer->reserve_frames * 2U;

        if (wanted <= (SIZE_MAX / sizeof(float))) {
            float *grown = realloc(buffer->samples, wanted * sizeof(float));

            if (grown == NULL) {
                buffer->grow_failed = true;
                return;
            }

            buffer->samples = grown;
            buffer->capacity = wanted;
        }
    }

    if (count > (SIZE_MAX - buffer->count) / MANO_OGG_READER_CHANNELS) {
        buffer->grow_failed = true;
        return;
    }

    const size_t needed = buffer->count + (count * MANO_OGG_READER_CHANNELS);

    if (needed > buffer->capacity) {
        size_t wanted = buffer->capacity == 0U ? 1024U : buffer->capacity;

        while (wanted < needed) {
            if (wanted > (SIZE_MAX / 2U) ||
                wanted * 2U > (SIZE_MAX / sizeof(float))) {
                buffer->grow_failed = true;
                return;
            }

            wanted *= 2U;
        }

        float *grown = realloc(buffer->samples, wanted * sizeof(float));

        if (grown == NULL) {
            buffer->grow_failed = true;
            return;
        }

        buffer->samples = grown;
        buffer->capacity = wanted;
    }

    mano_audio_pcm_interleave_stereo(left, right, count,
                                     buffer->samples + buffer->count);

    buffer->count = needed;
}

mano_stereo_clip_result_t mano_ogg_reader_decode_stereo(const char *path,
                                                        size_t path_size,
                                                        int sample_rate) {
    mano_stereo_clip_result_t result = {MANO_OK, NULL};

    size_t reserve_frames = 0U;
    ogg_reader_buffer buffer = {NULL, 0U, 0U, false, &reserve_frames};
    ogg_reader_stream stream = {0, 0U};

    const mano_status_t read = ogg_reader_read_stereo(
        path, path_size, &reserve_frames, ogg_reader_append, &buffer, &stream);

    if (read != MANO_OK) {
        free(buffer.samples);
        result.status = read;
        return result;
    }

    if (buffer.grow_failed) {
        free(buffer.samples);
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    int rate = stream.rate;
    float *samples = buffer.samples;
    size_t count = buffer.count;

    if (sample_rate > 0 && rate != sample_rate) {
        float *resampled = NULL;
        size_t resampled_count = 0U;

        const mano_status_t status = mano_audio_pcm_resample_interleaved(
            samples, count, MANO_OGG_READER_CHANNELS, rate, sample_rate,
            &resampled, &resampled_count);

        if (status != MANO_OK) {
            free(samples);
            result.status = status;
            return result;
        }

        free(samples);
        samples = resampled;
        count = resampled_count;
        rate = sample_rate;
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

typedef struct ogg_reader_loudness {
    double sum;
    size_t count;
} ogg_reader_loudness;

static void ogg_reader_sum(const float *left, const float *right, size_t count,
                           void *user) {
    ogg_reader_loudness *loudness = user;

    for (size_t frame = 0U; frame < count; ++frame) {
        const double left_value = left[frame];
        const double right_value = right[frame];

        loudness->sum +=
            (left_value * left_value) + (right_value * right_value);
    }

    loudness->count += count * MANO_OGG_READER_CHANNELS;
}

mano_audio_float_result_t mano_ogg_reader_loudness_gain(const char *path,
                                                        size_t path_size) {
    mano_audio_float_result_t result = {MANO_OK, 1.0F};

    ogg_reader_loudness loudness = {0.0, 0U};
    ogg_reader_stream stream = {0, 0U};

    const mano_status_t read = ogg_reader_read_stereo(
        path, path_size, NULL, ogg_reader_sum, &loudness, &stream);

    if (read != MANO_OK) {
        result.status = read;
        return result;
    }

    result.value = mano_audio_pcm_gain_from_mean_square(loudness.sum /
                                                        (double)loudness.count);

    return result;
}
