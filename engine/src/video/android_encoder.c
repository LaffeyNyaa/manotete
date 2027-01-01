#include "manotete/engine/video/android_encoder.h"

#if defined(__ANDROID__)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_timer.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/video/android_muxer.h"
#include "manotete/engine/video/codec_input_layout.h"
#include "manotete/engine/video/codec_input_layout_types.h"
#include "manotete/engine/video/encoder.h"
#include "manotete/engine/video/encoder_base_types.h"
#include "manotete/engine/video/encoder_types.h"
#include "manotete/engine/video/platform_encoder.h"
#include "manotete/engine/video/video_bitrate.h"
#include "manotete/engine/video/yuv420.h"
#include "manotete/engine/video/yuv420_types.h"

static const int32_t AUDIO_BITRATE = 128000;
static const int32_t AUDIO_MAX_INPUT_SIZE = 16384;
static const int32_t AAC_PROFILE_LC = 2;

// MediaCodec color formats: the flexible format takes whichever layout the
// codec prefers, the two fixed ones name semi-planar (NV12) and planar I420.
static const int32_t COLOR_FORMAT_SEMI_PLANAR = 0x15;
static const int32_t COLOR_FORMAT_PLANAR = 0x13;
static const int32_t COLOR_FORMAT_FLEXIBLE = 0x7F000789;

static const int64_t DEQUEUE_TIMEOUT_US = 10000;
static const int64_t INPUT_DEADLINE_MS = 2000;
static const int64_t FLUSH_DEADLINE_MS = 5000;
static const int64_t ENCODER_TIME_BASE = 1000000;

// One interleaved audio range the shared chunker handed down, split again to
// the codec's own input-buffer capacity.
typedef struct {
    size_t frames;
    size_t offset;
} audio_chunk_range;

typedef struct {
    mano_android_muxer_t *muxer;
    AMediaCodec *video_codec;
    AMediaCodec *audio_codec;
    bool video_eos;
    bool audio_eos;
    bool semi_planar;
    int width;
    int height;
    int video_stride;
    int video_slice_height;
    int frame_rate;
} android_encoder_state;

// The deadlines only compare one reading against another, so the monotonic
// tick counter SDL keeps is enough; it also needs no header the game's minimum
// API levels cannot offer, unlike `<threads.h>` and `timespec_get`.
static int64_t now_ms(void) { return (int64_t)SDL_GetTicks(); }

// SDL_Delay blocks for the whole interval the platform scheduler grants, which
// is what the original one-millisecond pause was for: a codec needs a moment
// between drains before it can accept an input buffer again.
static void sleep_one_ms(void) { SDL_Delay(1U); }

static void fail(mano_encoder_t *encoder, mano_encoder_failure_t failure) {
    mano_encoder_record_error(encoder, failure);
}

static mano_encoder_failure_t codec_failure(bool video) {
    return video ? MANO_ENCODER_FAILURE_VIDEO_FAILED
                 : MANO_ENCODER_FAILURE_AUDIO_FAILED;
}

static AMediaCodec *codec_for(const android_encoder_state *state, bool video) {
    return video ? state->video_codec : state->audio_codec;
}

static void release_codecs(android_encoder_state *state) {
    if (state->video_codec != NULL) {
        (void)AMediaCodec_stop(state->video_codec);
        (void)AMediaCodec_delete(state->video_codec);
        state->video_codec = NULL;
    }

    if (state->audio_codec != NULL) {
        (void)AMediaCodec_stop(state->audio_codec);
        (void)AMediaCodec_delete(state->audio_codec);
        state->audio_codec = NULL;
    }
}

static void teardown(android_encoder_state *state) {
    release_codecs(state);
    mano_android_muxer_abort(state->muxer);
}

static mano_status_t add_track(mano_encoder_t *encoder,
                               android_encoder_state *state, bool video) {
    if (mano_android_muxer_has_track(state->muxer, video)) {
        return MANO_OK;
    }

    AMediaFormat *format = AMediaCodec_getOutputFormat(codec_for(state, video));

    if (format == NULL) {
        fail(encoder, codec_failure(video));
        return MANO_ERR_STATE;
    }

    if (mano_android_muxer_add_track(state->muxer, video, format) != MANO_OK) {
        fail(encoder, codec_failure(video));
        return MANO_ERR_STATE;
    }

    if (mano_android_muxer_ensure_started(state->muxer, true) != MANO_OK) {
        fail(encoder, MANO_ENCODER_FAILURE_FINISH_FAILED);
        return MANO_ERR_STATE;
    }

    return MANO_OK;
}

static mano_status_t handle_output(mano_encoder_t *encoder,
                                   android_encoder_state *state, bool video,
                                   size_t index,
                                   const AMediaCodecBufferInfo *info) {
    AMediaCodec *const codec = codec_for(state, video);
    mano_status_t status = MANO_OK;

    const bool skip =
        info->size <= 0 ||
        (info->flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG) != 0U;

    if (!skip) {
        size_t capacity = 0;

        uint8_t *const buffer =
            AMediaCodec_getOutputBuffer(codec, index, &capacity);

        if (buffer == NULL) {
            fail(encoder, codec_failure(video));
            status = MANO_ERR_STATE;
        } else {
            AMediaCodecBufferInfo payload = *info;

            payload.offset = 0;

            if (mano_android_muxer_write(state->muxer, video,
                                         buffer + info->offset,
                                         &payload) != MANO_OK) {
                fail(encoder, MANO_ENCODER_FAILURE_FINISH_FAILED);
                status = MANO_ERR_STATE;
            }
        }
    }

    if (AMediaCodec_releaseOutputBuffer(codec, index, false) != AMEDIA_OK) {
        fail(encoder, codec_failure(video));
        status = MANO_ERR_STATE;
    }

    return ok;
}

static mano_status_t drain(mano_encoder_t *encoder,
                           android_encoder_state *state, bool video) {
    AMediaCodec *const codec = codec_for(state, video);

    if (codec == NULL) {
        return MANO_OK;
    }

    for (;;) {
        AMediaCodecBufferInfo info = {0};

        const ssize_t index = AMediaCodec_dequeueOutputBuffer(codec, &info, 0);

        if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
            return MANO_OK;
        }

        if (index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            if (add_track(encoder, state, video) != MANO_OK) {
                return MANO_ERR_STATE;
            }

            continue;
        }

        if (index == AMEDIACODEC_INFO_OUTPUT_BUFFERS_CHANGED) {
            continue;
        }

        if (index < 0) {
            fail(encoder, codec_failure(video));
            return MANO_ERR_STATE;
        }

        const mano_status_t status =
            handle_output(encoder, state, video, (size_t)index, &info);

        if ((info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0U) {
            if (video) {
                state->video_eos = true;
            } else {
                state->audio_eos = true;
            }

            return status;
        }

        if (status != MANO_OK) {
            return MANO_ERR_STATE;
        }
    }
}

static mano_status_t queue_eos(mano_encoder_t *encoder,
                               android_encoder_state *state, bool video) {
    AMediaCodec *const codec = codec_for(state, video);

    if (codec == NULL) {
        return MANO_OK;
    }

    const int64_t deadline = now_ms() + INPUT_DEADLINE_MS;

    for (;;) {
        if (now_ms() >= deadline) {
            fail(encoder, codec_failure(video));
            return MANO_ERR_STATE;
        }

        const ssize_t index =
            AMediaCodec_dequeueInputBuffer(codec, DEQUEUE_TIMEOUT_US);

        if (index >= 0) {
            if (AMediaCodec_queueInputBuffer(
                    codec, (size_t)index, 0, 0U, 0U,
                    AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != AMEDIA_OK) {
                fail(encoder, codec_failure(video));
                return MANO_ERR_STATE;
            }

            return MANO_OK;
        }

        if (index != AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
            fail(encoder, codec_failure(video));
            return MANO_ERR_STATE;
        }

        if (drain(encoder, state, true) != MANO_OK ||
            drain(encoder, state, false) != MANO_OK) {
            return MANO_ERR_STATE;
        }
    }
}

static mano_status_t queue_video_frame(mano_encoder_t *encoder,
                                       android_encoder_state *state,
                                       const uint8_t *rgba, size_t rgba_size,
                                       int64_t time) {
    const int64_t deadline = now_ms() + INPUT_DEADLINE_MS;

    const mano_yuv420_layout_t layout = {state->width, state->height,
                                         state->video_stride,
                                         state->video_slice_height};

    const size_t needed = mano_yuv420_layout_bytes(layout, state->semi_planar);

    for (;;) {
        if (now_ms() >= deadline) {
            fail(encoder, MANO_ENCODER_FAILURE_VIDEO_FAILED);
            return MANO_ERR_STATE;
        }

        const ssize_t index = AMediaCodec_dequeueInputBuffer(
            state->video_codec, DEQUEUE_TIMEOUT_US);

        if (index >= 0) {
            size_t capacity = 0;

            uint8_t *const buffer = AMediaCodec_getInputBuffer(
                state->video_codec, (size_t)index, &capacity);

            if (buffer == NULL || capacity < needed) {
                (void)AMediaCodec_queueInputBuffer(state->video_codec,
                                                   (size_t)index, 0, 0U,
                                                   (uint64_t)time, 0U);

                fail(encoder, MANO_ENCODER_FAILURE_VIDEO_FAILED);
                return MANO_ERR_STATE;
            }

            mano_yuv420_convert(buffer, needed, rgba, rgba_size, layout,
                                state->semi_planar);

            if (AMediaCodec_queueInputBuffer(state->video_codec, (size_t)index,
                                             0, needed, (uint64_t)time,
                                             0U) != AMEDIA_OK) {
                fail(encoder, MANO_ENCODER_FAILURE_VIDEO_FAILED);
                return MANO_ERR_STATE;
            }

            return MANO_OK;
        }

        if (index != AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
            fail(encoder, MANO_ENCODER_FAILURE_VIDEO_FAILED);
            return MANO_ERR_STATE;
        }

        if (drain(encoder, state, true) != MANO_OK ||
            drain(encoder, state, false) != MANO_OK) {
            return MANO_ERR_STATE;
        }
    }
}

static mano_status_t configure_video(mano_encoder_t *encoder,
                                     android_encoder_state *state) {
    const int32_t color_formats[] = {
        COLOR_FORMAT_SEMI_PLANAR, COLOR_FORMAT_PLANAR, COLOR_FORMAT_FLEXIBLE};

    AMediaFormat *format = AMediaFormat_new();

    if (format == NULL) {
        fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return MANO_ERR_STATE;
    }

    const mano_profile_t profile = {state->width, state->height,
                                    state->frame_rate};

    AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, "video/avc");
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_WIDTH, state->width);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_HEIGHT, state->height);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_BIT_RATE,
                          (int32_t)mano_bitrate(profile));

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_FRAME_RATE,
                          state->frame_rate);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE,
                          (int32_t)mano_yuv420_frame_bytes(
                              mano_yuv420_aligned_dimension(state->width),
                              mano_yuv420_aligned_dimension(state->height)));

    bool configured = false;

    for (size_t index = 0U;
         index < sizeof(color_formats) / sizeof(color_formats[0]); ++index) {
        state->video_codec = AMediaCodec_createEncoderByType("video/avc");

        if (state->video_codec == NULL) {
            break;
        }

        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_COLOR_FORMAT,
                              color_formats[index]);

        if (AMediaCodec_configure(state->video_codec, format, NULL, NULL,
                                  AMEDIACODEC_CONFIGURE_FLAG_ENCODE) ==
            AMEDIA_OK) {
            state->semi_planar = color_formats[index] != COLOR_FORMAT_PLANAR;
            configured = true;
            break;
        }

        (void)AMediaCodec_delete(state->video_codec);
        state->video_codec = NULL;
    }

    (void)AMediaFormat_delete(format);

    if (!configured) {
        fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return MANO_ERR_STATE;
    }

    const mano_codec_frame_size_t frame = {state->width, state->height};

    const mano_codec_input_layout_t layout =
        mano_codec_input_layout_query(state->video_codec, frame);

    state->video_stride = layout.stride;
    state->video_slice_height = layout.slice_height;

    if (AMediaCodec_start(state->video_codec) != AMEDIA_OK) {
        fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return MANO_ERR_STATE;
    }

    return MANO_OK;
}

static mano_status_t configure_audio(mano_encoder_t *encoder,
                                     android_encoder_state *state) {
    state->audio_codec = AMediaCodec_createEncoderByType("audio/mp4a-latm");

    if (state->audio_codec == NULL) {
        fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return MANO_ERR_STATE;
    }

    AMediaFormat *format = AMediaFormat_new();

    if (format == NULL) {
        fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return MANO_ERR_STATE;
    }

    AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, "audio/mp4a-latm");

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_SAMPLE_RATE,
                          MANO_AUDIO_RATE);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_CHANNEL_COUNT,
                          MANO_AUDIO_CHANNELS);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_BIT_RATE, AUDIO_BITRATE);
    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_AAC_PROFILE, AAC_PROFILE_LC);

    AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE,
                          AUDIO_MAX_INPUT_SIZE);

    const media_status_t configured =
        AMediaCodec_configure(state->audio_codec, format, NULL, NULL,
                              AMEDIACODEC_CONFIGURE_FLAG_ENCODE);

    (void)AMediaFormat_delete(format);

    if (configured != AMEDIA_OK) {
        fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return MANO_ERR_STATE;
    }

    if (AMediaCodec_start(state->audio_codec) != AMEDIA_OK) {
        fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return MANO_ERR_STATE;
    }

    return MANO_OK;
}

static mano_status_t queue_audio_chunk(mano_encoder_t *encoder,
                                       android_encoder_state *state,
                                       const int16_t *pcm,
                                       audio_chunk_range range,
                                       size_t *chunk_out) {
    const int64_t deadline = now_ms() + INPUT_DEADLINE_MS;

    for (;;) {
        if (now_ms() >= deadline) {
            fail(encoder, MANO_ENCODER_FAILURE_AUDIO_FAILED);
            return MANO_ERR_STATE;
        }

        const ssize_t index = AMediaCodec_dequeueInputBuffer(
            state->audio_codec, DEQUEUE_TIMEOUT_US);

        if (index >= 0) {
            size_t capacity = 0;

            uint8_t *const buffer = AMediaCodec_getInputBuffer(
                state->audio_codec, (size_t)index, &capacity);

            const size_t capacity_frames =
                capacity / MANO_AUDIO_BYTES_PER_FRAME;

            if (buffer == NULL || capacity_frames == 0U) {
                (void)AMediaCodec_queueInputBuffer(
                    state->audio_codec, (size_t)index, 0, 0U, 0U, 0U);

                fail(encoder, MANO_ENCODER_FAILURE_AUDIO_FAILED);
                return MANO_ERR_STATE;
            }

            const size_t remaining = range.frames - range.offset;

            const size_t chunk =
                remaining < capacity_frames ? remaining : capacity_frames;

            const size_t byte_count = chunk * MANO_AUDIO_BYTES_PER_FRAME;

            const int16_t *const source =
                pcm + range.offset * (size_t)MANO_AUDIO_CHANNELS;

            memcpy(buffer, source, byte_count);

            const int64_t time = mano_encoder_audio_timestamp(encoder);

            mano_encoder_advance_audio(encoder, (int64_t)chunk);

            if (AMediaCodec_queueInputBuffer(state->audio_codec, (size_t)index,
                                             0, byte_count, (uint64_t)time,
                                             0U) != AMEDIA_OK) {
                fail(encoder, MANO_ENCODER_FAILURE_AUDIO_FAILED);
                return MANO_ERR_STATE;
            }

            *chunk_out = chunk;
            return MANO_OK;
        }

        if (index != AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
            fail(encoder, MANO_ENCODER_FAILURE_AUDIO_FAILED);
            return MANO_ERR_STATE;
        }

        if (drain(encoder, state, true) != MANO_OK ||
            drain(encoder, state, false) != MANO_OK) {
            return MANO_ERR_STATE;
        }
    }
}

static void drain_until_eos(mano_encoder_t *encoder,
                            android_encoder_state *state, bool video,
                            int64_t deadline) {
    for (;;) {
        if (video ? state->video_eos : state->audio_eos) {
            return;
        }

        if (now_ms() >= deadline) {
            return;
        }

        if (drain(encoder, state, video) != MANO_OK ||
            drain(encoder, state, !video) != MANO_OK) {
            return;
        }

        sleep_one_ms();
    }
}

static void *android_create(void) {
    android_encoder_state *state = calloc(1U, sizeof(android_encoder_state));

    if (state == NULL) {
        return NULL;
    }

    state->muxer = mano_android_muxer_create();

    if (state->muxer == NULL) {
        free(state);
        return NULL;
    }

    return state;
}

static void android_destroy(void *platform) {
    android_encoder_state *state = platform;

    if (state == NULL) {
        return;
    }

    release_codecs(state);
    mano_android_muxer_destroy(state->muxer);
    free(state);
}

static int64_t android_time_base(void) { return ENCODER_TIME_BASE; }

static mano_status_t android_do_open(mano_encoder_t *encoder, void *platform,
                                     const mano_encoder_config_t *settings) {
    android_encoder_state *state = platform;

    if ((settings->width % 2) != 0 || (settings->height % 2) != 0) {
        fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return MANO_ERR_INVALID;
    }

    state->width = settings->width;
    state->height = settings->height;
    state->frame_rate = settings->frame_rate;

    if (mano_android_muxer_open(state->muxer, settings->path,
                                strlen(settings->path)) != MANO_OK) {
        teardown(state);
        fail(encoder, MANO_ENCODER_FAILURE_OPEN_FAILED);
        return MANO_ERR_IO;
    }

    if (configure_video(encoder, state) != MANO_OK) {
        teardown(state);
        return MANO_ERR_IO;
    }

    if (configure_audio(encoder, state) != MANO_OK) {
        teardown(state);
        return MANO_ERR_IO;
    }

    return MANO_OK;
}

static mano_status_t android_do_write_video(mano_encoder_t *encoder,
                                            void *platform,
                                            const mano_frame_request_t *frame) {
    android_encoder_state *state = platform;

    if (state->video_codec == NULL) {
        fail(encoder, MANO_ENCODER_FAILURE_VIDEO_FAILED);
        return MANO_ERR_STATE;
    }

    const size_t pixel_count = (size_t)state->width * (size_t)state->height;

    if (pixel_count > (SIZE_MAX / 4U)) {
        fail(encoder, MANO_ENCODER_FAILURE_VIDEO_FAILED);
        return MANO_ERR_RANGE;
    }

    if (queue_video_frame(encoder, state, frame->rgba, pixel_count * 4U,
                          frame->timestamp) != MANO_OK) {
        return MANO_ERR_IO;
    }

    if (drain(encoder, state, false) != MANO_OK ||
        drain(encoder, state, true) != MANO_OK) {
        return MANO_ERR_IO;
    }

    return MANO_OK;
}

static mano_status_t android_do_write_audio(mano_encoder_t *encoder,
                                            void *platform, const int16_t *pcm,
                                            size_t frames) {
    android_encoder_state *state = platform;

    if (state->audio_codec == NULL) {
        fail(encoder, MANO_ENCODER_FAILURE_AUDIO_FAILED);
        return MANO_ERR_STATE;
    }

    size_t offset = 0U;

    while (offset < frames) {
        size_t chunk = 0U;

        const audio_chunk_range range = {frames, offset};

        if (queue_audio_chunk(encoder, state, pcm, range, &chunk) != MANO_OK) {
            return MANO_ERR_IO;
        }

        offset += chunk;
    }

    if (drain(encoder, state, false) != MANO_OK ||
        drain(encoder, state, true) != MANO_OK) {
        return MANO_ERR_IO;
    }

    return MANO_OK;
}

static mano_status_t android_do_finish(mano_encoder_t *encoder,
                                       void *platform) {
    android_encoder_state *state = platform;

    if (state->video_codec == NULL && state->audio_codec == NULL) {
        fail(encoder, MANO_ENCODER_FAILURE_FINISH_FAILED);
        return MANO_ERR_STATE;
    }

    const bool has_video = mano_encoder_has_video(encoder);
    const bool has_audio = mano_encoder_has_audio(encoder);

    bool eos_queued = true;

    if (has_video && queue_eos(encoder, state, true) != MANO_OK) {
        eos_queued = false;
    }

    if (has_audio && queue_eos(encoder, state, false) != MANO_OK) {
        eos_queued = false;
    }

    if (eos_queued) {
        const int64_t deadline = now_ms() + FLUSH_DEADLINE_MS;

        if (has_video) {
            drain_until_eos(encoder, state, true, deadline);
        }

        if (has_audio) {
            drain_until_eos(encoder, state, false, deadline);
        }
    }

    if (mano_android_muxer_ensure_started(state->muxer, false) != MANO_OK ||
        !mano_android_muxer_started(state->muxer)) {
        teardown(state);
        fail(encoder, MANO_ENCODER_FAILURE_FINISH_FAILED);
        return MANO_ERR_IO;
    }

    if (mano_encoder_error(encoder) != MANO_ENCODER_FAILURE_NONE) {
        teardown(state);
        return MANO_ERR_IO;
    }

    if (mano_android_muxer_finish(state->muxer) != MANO_OK) {
        release_codecs(state);
        fail(encoder, MANO_ENCODER_FAILURE_FINISH_FAILED);
        return MANO_ERR_IO;
    }

    release_codecs(state);
    return MANO_OK;
}

static void android_do_cancel(mano_encoder_t *encoder, void *platform) {
    (void)encoder;
    teardown(platform);
}

const mano_platform_encoder_ops_t mano_android_ops = {
    android_create,    android_destroy,        android_time_base,
    android_do_open,   android_do_write_video, android_do_write_audio,
    android_do_finish, android_do_cancel,
};

#else

// MediaCodec only exists on Android; the declaration keeps this translation
// unit non-empty elsewhere.
extern int mano_android_encoder_stub;

#endif
