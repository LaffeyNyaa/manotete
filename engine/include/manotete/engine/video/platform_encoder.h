#ifndef MANO_ENGINE_VIDEO_PLATFORM_ENCODER_H
#define MANO_ENGINE_VIDEO_PLATFORM_ENCODER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/video/platform_encoder_types.h"

/// Shared audio format of both platform encoders: 48 kHz stereo 16-bit PCM,
/// fed in chunks of at most `MANO_AUDIO_CHUNK_FRAMES` per
/// sample.
enum {
    MANO_AUDIO_RATE = 48000,
    MANO_AUDIO_CHANNELS = 2,
    MANO_AUDIO_BYTES_PER_FRAME = 4,
    MANO_AUDIO_CHUNK_FRAMES = 16384
};

/// Latches the first failure on the handle so a later call cannot overwrite
/// it.
/// @param encoder Handle the platform call runs against.
/// @param error Failure to record when none is recorded yet.
/// @return Always false, for use in return statements.
bool mano_encoder_record_error(mano_encoder_t *encoder,
                               mano_encoder_failure_t error);

/// @return Presentation timestamp of the next audio sample, in the platform's
/// tick base.
int64_t mano_encoder_audio_timestamp(const mano_encoder_t *encoder);

/// Counts `frames` stereo frames as written, so the next sample starts after
/// them.
void mano_encoder_advance_audio(mano_encoder_t *encoder, int64_t frames);

/// @return True once at least one video frame was written.
bool mano_encoder_has_video(const mano_encoder_t *encoder);

/// @return True once at least one audio frame was written.
bool mano_encoder_has_audio(const mano_encoder_t *encoder);

#endif // MANO_ENGINE_VIDEO_PLATFORM_ENCODER_H
