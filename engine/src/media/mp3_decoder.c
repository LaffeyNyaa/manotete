#include "manotete/engine/media/mp3_decoder.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

// dr_mp3 is header-only; this translation unit is the one that emits its
// implementation, and stdio helpers stay off because every file reaches the
// decoder through the platform read layer.
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO

#include <dr_mp3/dr_mp3.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/platform/file_io.h"

// Frames pulled from dr_mp3 per call.
#define MANO_MP3_DECODER_CHUNK_FRAMES 4096U
#define MANO_MP3_DECODER_CHANNELS 2U

typedef struct mp3_frame_buffer {
    float *samples;
    size_t count;
    size_t capacity;
} mp3_frame_buffer;

static bool mp3_buffer_reserve(mp3_frame_buffer *buffer, size_t needed) {
    if (needed <= buffer->capacity) {
        return true;
    }

    size_t capacity = buffer->capacity == 0U ? 8192U : buffer->capacity;

    while (capacity < needed) {
        if (capacity > (SIZE_MAX / 2U) ||
            capacity * 2U > (SIZE_MAX / sizeof(float))) {
            return false;
        }

        capacity *= 2U;
    }

    float *grown = realloc(buffer->samples, capacity * sizeof(float));

    if (grown == NULL) {
        return false;
    }

    buffer->samples = grown;
    buffer->capacity = capacity;
    return true;
}

mano_status_t mano_mp3_decoder_decode_frames(const char *path, size_t path_size,
                                             mano_mp3_frames_t *out) {
    if (out == NULL || path == NULL || path_size == 0U) {
        return MANO_ERR_INVALID;
    }

    out->samples = NULL;
    out->frame_count = 0U;
    out->rate = 0;

    const mano_bytes_result_t loaded = mano_file_io_read(path, path_size);

    if (loaded.status != MANO_OK) {
        free(loaded.data);
        return loaded.status;
    }

    const size_t size = loaded.size;
    const uint8_t *bytes = loaded.data;

    if (size == 0U || bytes == NULL) {
        free(loaded.data);
        return MANO_ERR_PARSE;
    }

    drmp3 source;

    if (drmp3_init_memory(&source, bytes, size, NULL) == 0) {
        free(loaded.data);
        return MANO_ERR_PARSE;
    }

    const int rate = (int)source.sampleRate;
    const size_t channels = (size_t)source.channels;
    const size_t right = channels > 1U ? 1U : 0U;

    if (channels == 0U || rate <= 0) {
        drmp3_uninit(&source);
        free(loaded.data);
        return MANO_ERR_PARSE;
    }

    const size_t chunk_frames = MANO_MP3_DECODER_CHUNK_FRAMES;

    float *chunk = NULL;

    if (chunk_frames <= (SIZE_MAX / sizeof(float)) / channels) {
        chunk = malloc(chunk_frames * channels * sizeof(float));
    }

    if (chunk == NULL) {
        drmp3_uninit(&source);
        free(loaded.data);
        return MANO_ERR_ALLOC;
    }

    mp3_frame_buffer result = {NULL, 0U, 0U};
    mano_status_t status = MANO_OK;

    for (;;) {
        const size_t got = (size_t)drmp3_read_pcm_frames_f32(
            &source, (drmp3_uint64)chunk_frames, chunk);

        if (got == 0U) {
            break;
        }

        if (got > (SIZE_MAX - result.count) / MANO_MP3_DECODER_CHANNELS ||
            !mp3_buffer_reserve(
                &result, result.count + (got * MANO_MP3_DECODER_CHANNELS))) {
            status = MANO_ERR_ALLOC;
            break;
        }

        for (size_t frame = 0U; frame < got; ++frame) {
            const size_t base = frame * channels;

            const size_t target =
                result.count + (frame * MANO_MP3_DECODER_CHANNELS);

            result.samples[target] = chunk[base];
            result.samples[target + 1U] = chunk[base + right];
        }

        result.count += got * MANO_MP3_DECODER_CHANNELS;

        if (got < chunk_frames) {
            break;
        }
    }

    free(chunk);
    drmp3_uninit(&source);
    free(loaded.data);

    if (status != MANO_OK) {
        free(result.samples);
        return status;
    }

    if (result.count == 0U || rate <= 0) {
        free(result.samples);
        return MANO_ERR_PARSE;
    }

    out->samples = result.samples;
    out->frame_count = result.count / MANO_MP3_DECODER_CHANNELS;
    out->rate = rate;
    return MANO_OK;
}
