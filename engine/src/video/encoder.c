#include "manotete/engine/video/encoder.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/video/encoder_base_types.h"
#include "manotete/engine/video/encoder_types.h"
#include "manotete/engine/video/platform_encoder.h"

#if defined(_WIN32)
#include "manotete/engine/video/windows_encoder.h"
#elif defined(__ANDROID__)
#include "manotete/engine/video/android_encoder.h"
#endif

// The shared lifecycle the original non-virtual interface owned: config
// validation, timestamps, audio chunking, first-error latching and the
// finished/cancelled flags live here, so a platform file only talks to its own
// codec API. The platform is reached through one function table selected at
// build time, which replaces the C++ virtual dispatch.
struct mano_encoder {
    const mano_platform_encoder_ops_t *ops;
    void *platform;
    mano_encoder_failure_t failure;
    bool open;
    bool finished;
    bool cancelled;
    int frame_rate;
    int64_t frame_index;
    int64_t audio_frames;
};

static const mano_platform_encoder_ops_t *select_platform_ops(void) {
#if defined(_WIN32)
    return &mano_windows_ops;
#elif defined(__ANDROID__)
    return &mano_android_ops;
#else
    // Desktop Linux ships no built-in encoder, which the version range of the
    // supported distributions cannot promise; `open` reports it unsupported.
    return NULL;
#endif
}

bool mano_encoder_record_error(mano_encoder_t *encoder,
                               mano_encoder_failure_t error) {
    if (encoder == NULL) {
        return false;
    }

    if (encoder->failure == MANO_ENCODER_FAILURE_NONE) {
        encoder->failure = error;
    }

    return false;
}

int64_t mano_encoder_audio_timestamp(const mano_encoder_t *encoder) {
    if (encoder == NULL || encoder->ops == NULL) {
        return 0;
    }

    return encoder->audio_frames * encoder->ops->time_base() / MANO_AUDIO_RATE;
}

void mano_encoder_advance_audio(mano_encoder_t *encoder, int64_t frames) {
    if (encoder == NULL) {
        return;
    }

    encoder->audio_frames += frames;
}

bool mano_encoder_has_video(const mano_encoder_t *encoder) {
    return encoder != NULL && encoder->frame_index > 0;
}

bool mano_encoder_has_audio(const mano_encoder_t *encoder) {
    return encoder != NULL && encoder->audio_frames > 0;
}

bool mano_encoder_available(void) { return select_platform_ops() != NULL; }

mano_encoder_t *mano_encoder_create(void) {
    mano_encoder_t *encoder = calloc(1U, sizeof(mano_encoder_t));

    if (encoder == NULL) {
        return NULL;
    }

    encoder->ops = select_platform_ops();
    return encoder;
}

void mano_encoder_destroy(mano_encoder_t *encoder) {
    if (encoder == NULL) {
        return;
    }

    mano_encoder_cancel(encoder);

    if (encoder->platform != NULL && encoder->ops != NULL) {
        encoder->ops->destroy(encoder->platform);
    }

    free(encoder);
}

static bool config_is_valid(const mano_encoder_config_t *settings) {
    return settings != NULL && settings->path != NULL &&
           settings->path[0] != '\0' && settings->width > 0 &&
           settings->height > 0 && settings->frame_rate > 0;
}

bool mano_encoder_open(mano_encoder_t *encoder,
                       const mano_encoder_config_t *settings) {
    if (encoder == NULL) {
        return false;
    }

    if (encoder->ops == NULL) {
        return mano_encoder_record_error(encoder,
                                         MANO_ENCODER_FAILURE_UNSUPPORTED);
    }

    // One handle owns one output, so a second open would leak the first one's
    // file and streams.
    if (encoder->open || !config_is_valid(settings)) {
        return mano_encoder_record_error(encoder,
                                         MANO_ENCODER_FAILURE_OPEN_FAILED);
    }

    encoder->platform = encoder->ops->create();

    if (encoder->platform == NULL) {
        return mano_encoder_record_error(encoder,
                                         MANO_ENCODER_FAILURE_OPEN_FAILED);
    }

    encoder->frame_rate = settings->frame_rate;

    if (!encoder->ops->do_open(encoder, encoder->platform, settings) &&
        encoder->failure == MANO_ENCODER_FAILURE_NONE) {
        return mano_encoder_record_error(encoder,
                                         MANO_ENCODER_FAILURE_OPEN_FAILED);
    }

    if (encoder->failure != MANO_ENCODER_FAILURE_NONE) {
        return false;
    }

    encoder->open = true;
    return true;
}

bool mano_encoder_write_video(mano_encoder_t *encoder, const uint8_t *rgba) {
    if (encoder == NULL) {
        return false;
    }

    if (!encoder->open || encoder->cancelled || encoder->finished ||
        rgba == NULL) {
        return mano_encoder_record_error(encoder,
                                         MANO_ENCODER_FAILURE_VIDEO_FAILED);
    }

    const int64_t base = encoder->ops->time_base();

    const mano_frame_request_t frame = {
        rgba,
        encoder->frame_index * base / encoder->frame_rate,
        base / encoder->frame_rate,
    };

    if (!encoder->ops->do_write_video(encoder, encoder->platform, &frame)) {
        if (encoder->failure == MANO_ENCODER_FAILURE_NONE) {
            return mano_encoder_record_error(encoder,
                                             MANO_ENCODER_FAILURE_VIDEO_FAILED);
        }

        return false;
    }

    ++encoder->frame_index;
    return true;
}

bool mano_encoder_write_audio(mano_encoder_t *encoder, const int16_t *pcm,
                              size_t frames) {
    if (encoder == NULL) {
        return false;
    }

    if (!encoder->open) {
        return mano_encoder_record_error(encoder,
                                         MANO_ENCODER_FAILURE_AUDIO_FAILED);
    }

    // An empty block succeeds whatever else the handle is doing, the same
    // short-circuit the original base class took.
    if (frames == 0U) {
        return true;
    }

    if (encoder->cancelled || encoder->finished || pcm == NULL) {
        return mano_encoder_record_error(encoder,
                                         MANO_ENCODER_FAILURE_AUDIO_FAILED);
    }

    size_t offset = 0U;

    while (offset < frames) {
        const size_t remaining = frames - offset;

        const size_t chunk = remaining < MANO_AUDIO_CHUNK_FRAMES
                                 ? remaining
                                 : MANO_AUDIO_CHUNK_FRAMES;

        if (!encoder->ops->do_write_audio(encoder, encoder->platform,
                                          pcm + offset * MANO_AUDIO_CHANNELS,
                                          chunk)) {
            if (encoder->failure == MANO_ENCODER_FAILURE_NONE) {
                return mano_encoder_record_error(
                    encoder, MANO_ENCODER_FAILURE_AUDIO_FAILED);
            }

            return false;
        }

        offset += chunk;
    }

    return true;
}

bool mano_encoder_finish(mano_encoder_t *encoder) {
    if (encoder == NULL) {
        return false;
    }

    if (!encoder->open || encoder->cancelled || encoder->finished) {
        return mano_encoder_record_error(encoder,
                                         MANO_ENCODER_FAILURE_FINISH_FAILED);
    }

    const bool finalized = encoder->ops->do_finish(encoder, encoder->platform);

    if (finalized) {
        encoder->finished = true;
    } else if (encoder->failure == MANO_ENCODER_FAILURE_NONE) {
        (void)mano_encoder_record_error(encoder,
                                        MANO_ENCODER_FAILURE_FINISH_FAILED);
    }

    return finalized && encoder->failure == MANO_ENCODER_FAILURE_NONE;
}

void mano_encoder_cancel(mano_encoder_t *encoder) {
    if (encoder == NULL) {
        return;
    }

    if (!encoder->open || encoder->cancelled || encoder->finished) {
        return;
    }

    encoder->cancelled = true;
    encoder->ops->do_cancel(encoder, encoder->platform);
}

mano_encoder_failure_t mano_encoder_error(const mano_encoder_t *encoder) {
    return encoder != NULL ? encoder->failure : MANO_ENCODER_FAILURE_NONE;
}
