#include "manotete/engine/media/ogg_encoder.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <ogg/ogg.h>
#include <vorbis/codec.h>
#include <vorbis/vorbisenc.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_types.h"
#include "manotete/engine/media/byte_buffer.h"
#include "manotete/engine/media/stereo_clip.h"
#include "manotete/engine/platform/file_io.h"

// Encoder tuning: stereo VBR at 0.4, fed in blocks of 1024 frames.
#define MANO_OGG_ENCODER_QUALITY 0.4F
#define MANO_OGG_ENCODER_CHANNELS 2
#define MANO_OGG_ENCODER_BLOCK_FRAMES 1024U
#define MANO_OGG_ENCODER_STEREO_CHANNELS 2U
// First block the byte sink allocates; later appends double it.
#define MANO_OGG_ENCODER_MIN_CAPACITY 4096U

typedef enum ogg_encoder_stage {
    OGG_ENCODER_STAGE_NONE = 0,
    OGG_ENCODER_STAGE_INFO,
    OGG_ENCODER_STAGE_COMMENT,
    OGG_ENCODER_STAGE_DSP,
    OGG_ENCODER_STAGE_BLOCK,
    OGG_ENCODER_STAGE_STREAM
} ogg_encoder_stage;

struct mano_ogg_encoder {
    // Zeroed before the library fills them, so an early failure still hands
    // release() objects that were never brought up. The five libvorbis/ogg
    // objects are opened and cleared in stage order.
    vorbis_info info;
    vorbis_comment comment;
    vorbis_dsp_state dsp;
    vorbis_block block;
    ogg_stream_state stream;
    ogg_encoder_stage up_to;
    bool ready;
};

static void ogg_encoder_release(mano_ogg_encoder_t *encoder) {
    const ogg_encoder_stage reached = encoder->up_to;

    encoder->up_to = OGG_ENCODER_STAGE_NONE;

    if (reached >= OGG_ENCODER_STAGE_STREAM) {
        ogg_stream_clear(&encoder->stream);
    }

    if (reached >= OGG_ENCODER_STAGE_BLOCK) {
        vorbis_block_clear(&encoder->block);
    }

    if (reached >= OGG_ENCODER_STAGE_DSP) {
        vorbis_dsp_clear(&encoder->dsp);
    }

    if (reached >= OGG_ENCODER_STAGE_COMMENT) {
        vorbis_comment_clear(&encoder->comment);
    }

    if (reached >= OGG_ENCODER_STAGE_INFO) {
        vorbis_info_clear(&encoder->info);
    }
}

mano_status_t mano_ogg_encoder_create(int sample_rate, unsigned int serial,
                                      mano_ogg_encoder_t **out) {
    if (out == NULL || sample_rate <= 0) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_ogg_encoder_t *encoder = calloc(1U, sizeof(*encoder));

    if (encoder == NULL) {
        return MANO_ERR_ALLOC;
    }

    vorbis_info_init(&encoder->info);
    encoder->up_to = OGG_ENCODER_STAGE_INFO;

    if (vorbis_encode_init_vbr(&encoder->info, MANO_OGG_ENCODER_CHANNELS,
                               (long)sample_rate,
                               MANO_OGG_ENCODER_QUALITY) != 0) {
        ogg_encoder_release(encoder);
        free(encoder);
        return MANO_ERR_STATE;
    }

    vorbis_comment_init(&encoder->comment);
    encoder->up_to = OGG_ENCODER_STAGE_COMMENT;

    if (vorbis_analysis_init(&encoder->dsp, &encoder->info) != 0) {
        ogg_encoder_release(encoder);
        free(encoder);
        return MANO_ERR_STATE;
    }

    encoder->up_to = OGG_ENCODER_STAGE_DSP;

    if (vorbis_block_init(&encoder->dsp, &encoder->block) != 0) {
        ogg_encoder_release(encoder);
        free(encoder);
        return MANO_ERR_STATE;
    }

    encoder->up_to = OGG_ENCODER_STAGE_BLOCK;

    if (ogg_stream_init(&encoder->stream, (int)serial) != 0) {
        ogg_encoder_release(encoder);
        free(encoder);
        return MANO_ERR_STATE;
    }

    encoder->up_to = OGG_ENCODER_STAGE_STREAM;
    encoder->ready = true;
    *out = encoder;
    return MANO_OK;
}

void mano_ogg_encoder_destroy(mano_ogg_encoder_t *encoder) {
    if (encoder == NULL) {
        return;
    }

    ogg_encoder_release(encoder);
    free(encoder);
}

static mano_status_t ogg_encoder_reserve(mano_byte_buffer_t *output,
                                         size_t needed) {
    if (needed <= output->capacity) {
        return MANO_OK;
    }

    size_t capacity = output->capacity == 0U ? MANO_OGG_ENCODER_MIN_CAPACITY
                                             : output->capacity;

    while (capacity < needed) {
        // A doubling past SIZE_MAX would wrap; take the exact size instead so
        // a block that still fits is served.
        if (capacity > (SIZE_MAX / 2U)) {
            capacity = needed;
            break;
        }

        capacity *= 2U;
    }

    uint8_t *grown = realloc(output->data, capacity);

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    output->data = grown;
    output->capacity = capacity;
    return MANO_OK;
}

static mano_status_t ogg_encoder_append_bytes(mano_byte_buffer_t *output,
                                              const uint8_t *data,
                                              size_t size) {
    if (size == 0U) {
        return MANO_OK;
    }

    if (size > SIZE_MAX - output->size) {
        return MANO_ERR_RANGE;
    }

    const mano_status_t reserved =
        ogg_encoder_reserve(output, output->size + size);

    if (reserved != MANO_OK) {
        return reserved;
    }

    memcpy(output->data + output->size, data, size);
    output->size += size;
    return MANO_OK;
}

static mano_status_t ogg_encoder_append_page(mano_byte_buffer_t *output,
                                             const ogg_page *page) {
    mano_status_t status = ogg_encoder_append_bytes(output, page->header,
                                                    (size_t)page->header_len);

    if (status != MANO_OK) {
        return status;
    }

    return ogg_encoder_append_bytes(output, page->body, (size_t)page->body_len);
}

static mano_status_t ogg_encoder_flush_pages(mano_ogg_encoder_t *encoder,
                                             mano_byte_buffer_t *output) {
    ogg_page page;

    while (ogg_stream_flush(&encoder->stream, &page) != 0) {
        const mano_status_t status = ogg_encoder_append_page(output, &page);

        if (status != MANO_OK) {
            return status;
        }
    }

    return MANO_OK;
}

mano_status_t mano_ogg_encoder_write_headers(mano_ogg_encoder_t *encoder,
                                             mano_byte_buffer_t *output) {
    if (encoder == NULL || output == NULL) {
        return MANO_ERR_INVALID;
    }

    ogg_packet identification;
    ogg_packet comment_packet;
    ogg_packet setup;

    if (vorbis_analysis_headerout(&encoder->dsp, &encoder->comment,
                                  &identification, &comment_packet,
                                  &setup) != 0) {
        return MANO_ERR_STATE;
    }

    ogg_stream_packetin(&encoder->stream, &identification);
    ogg_stream_packetin(&encoder->stream, &comment_packet);
    ogg_stream_packetin(&encoder->stream, &setup);

    return ogg_encoder_flush_pages(encoder, output);
}

static mano_status_t ogg_encoder_drain(mano_ogg_encoder_t *encoder,
                                       mano_byte_buffer_t *output) {
    ogg_page page;

    while (vorbis_analysis_blockout(&encoder->dsp, &encoder->block) == 1) {
        if (vorbis_analysis(&encoder->block, NULL) != 0 ||
            vorbis_bitrate_addblock(&encoder->block) != 0) {
            return MANO_ERR_STATE;
        }

        ogg_packet packet;

        while (vorbis_bitrate_flushpacket(&encoder->dsp, &packet) != 0) {
            ogg_stream_packetin(&encoder->stream, &packet);

            while (ogg_stream_pageout(&encoder->stream, &page) != 0) {
                const mano_status_t status =
                    ogg_encoder_append_page(output, &page);

                if (status != MANO_OK) {
                    return status;
                }
            }
        }
    }

    return MANO_OK;
}

static mano_status_t ogg_encoder_submit(mano_ogg_encoder_t *encoder,
                                        const float *interleaved,
                                        size_t frames) {
    float **rows = vorbis_analysis_buffer(&encoder->dsp, (int)frames);

    if (rows == NULL) {
        return MANO_ERR_STATE;
    }

    float *left = rows[0];
    float *right = rows[1];

    for (size_t frame = 0U; frame < frames; ++frame) {
        left[frame] = interleaved[frame * MANO_OGG_ENCODER_STEREO_CHANNELS];

        right[frame] =
            interleaved[(frame * MANO_OGG_ENCODER_STEREO_CHANNELS) + 1U];
    }

    return MANO_OK;
}

mano_status_t mano_ogg_encoder_write_pcm(mano_ogg_encoder_t *encoder,
                                         const mano_stereo_clip_t *source,
                                         mano_byte_buffer_t *output) {
    if (encoder == NULL || source == NULL || output == NULL) {
        return MANO_ERR_INVALID;
    }

    const float *samples = mano_stereo_clip_const_samples(source);
    const size_t frame_count = mano_stereo_clip_frame_count(source);

    if (samples == NULL && frame_count > 0U) {
        return MANO_ERR_INVALID;
    }

    for (size_t first_frame = 0U; first_frame < frame_count;
         first_frame += MANO_OGG_ENCODER_BLOCK_FRAMES) {
        const size_t remaining = frame_count - first_frame;

        const size_t frames = remaining < MANO_OGG_ENCODER_BLOCK_FRAMES
                                  ? remaining
                                  : MANO_OGG_ENCODER_BLOCK_FRAMES;

        const mano_status_t submitted = ogg_encoder_submit(
            encoder, samples + (first_frame * MANO_OGG_ENCODER_STEREO_CHANNELS),
            frames);

        if (submitted != MANO_OK) {
            return submitted;
        }

        if (vorbis_analysis_wrote(&encoder->dsp, (int)frames) != 0) {
            return MANO_ERR_STATE;
        }

        const mano_status_t drained = ogg_encoder_drain(encoder, output);

        if (drained != MANO_OK) {
            return drained;
        }
    }

    return MANO_OK;
}

mano_status_t mano_ogg_encoder_finish(mano_ogg_encoder_t *encoder,
                                      mano_byte_buffer_t *output) {
    if (encoder == NULL || output == NULL) {
        return MANO_ERR_INVALID;
    }

    if (vorbis_analysis_wrote(&encoder->dsp, 0) != 0) {
        return MANO_ERR_STATE;
    }

    const mano_status_t drained = ogg_encoder_drain(encoder, output);

    if (drained != MANO_OK) {
        return drained;
    }

    return ogg_encoder_flush_pages(encoder, output);
}

mano_status_t mano_ogg_encoder_encode_file(const char *path, size_t path_size,
                                           const mano_stereo_clip_t *source,
                                           unsigned int serial) {
    if (source == NULL || mano_stereo_clip_sample_count(source) == 0U ||
        mano_stereo_clip_sample_rate(source) <= 0 || path == NULL ||
        path_size == 0U) {
        return MANO_ERR_INVALID;
    }

    mano_ogg_encoder_t *encoder = NULL;

    const mano_status_t created = mano_ogg_encoder_create(
        mano_stereo_clip_sample_rate(source), serial, &encoder);

    if (created != MANO_OK) {
        return created;
    }

    mano_byte_buffer_t output = {NULL, 0U, 0U};

    mano_status_t status = mano_ogg_encoder_write_headers(encoder, &output);

    if (status == MANO_OK) {
        status = mano_ogg_encoder_write_pcm(encoder, source, &output);
    }

    if (status == MANO_OK) {
        status = mano_ogg_encoder_finish(encoder, &output);
    }

    if (status == MANO_OK) {
        status = mano_file_io_write(path, path_size, output.data, output.size);
    }

    free(output.data);
    mano_ogg_encoder_destroy(encoder);
    return status;
}

mano_status_t mano_ogg_encoder_encode_mono_file(const char *path,
                                                size_t path_size,
                                                const mano_mono_pcm_t *source,
                                                unsigned int serial) {
    if (source == NULL || source->samples == NULL ||
        source->sample_count == 0U || source->sample_rate <= 0) {
        return MANO_ERR_INVALID;
    }

    if (source->sample_count > (SIZE_MAX / MANO_OGG_ENCODER_STEREO_CHANNELS)) {
        return MANO_ERR_RANGE;
    }

    mano_stereo_clip_t *clip = NULL;

    const mano_status_t created =
        mano_stereo_clip_create(source->sample_rate, &clip);

    if (created != MANO_OK) {
        return created;
    }

    const mano_status_t resized = mano_stereo_clip_resize(
        clip, source->sample_count * MANO_OGG_ENCODER_STEREO_CHANNELS);

    if (resized != MANO_OK) {
        mano_stereo_clip_destroy(clip);
        return resized;
    }

    float *samples = mano_stereo_clip_samples(clip);

    for (size_t frame = 0U; frame < source->sample_count; ++frame) {
        const float value = source->samples[frame];
        samples[frame * MANO_OGG_ENCODER_STEREO_CHANNELS] = value;
        samples[(frame * MANO_OGG_ENCODER_STEREO_CHANNELS) + 1U] = value;
    }

    const mano_status_t written =
        mano_ogg_encoder_encode_file(path, path_size, clip, serial);

    mano_stereo_clip_destroy(clip);
    return written;
}
