#ifndef MANO_ENGINE_VIDEO_ENCODER_H
#define MANO_ENGINE_VIDEO_ENCODER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/video/encoder_types.h"

/// Writes an MP4 with H.264 video and AAC audio through the platform encoder
/// (Media Foundation on Windows, MediaCodec on Android). The handle is opaque
/// and owns its output; `cancel` closes it and removes the partially written
/// file.
typedef struct mano_encoder mano_encoder_t;

/// @return True when the platform provides its built-in MP4 encoder.
bool mano_encoder_available(void);

/// Creates a closed encoder; nothing is written until `open` succeeds.
/// @return The new handle, or NULL when it cannot be allocated.
mano_encoder_t *mano_encoder_create(void);

/// Closes a still-open encoder as `cancel` does, then releases the handle;
/// NULL is a no-op.
void mano_encoder_destroy(mano_encoder_t *encoder);

/// Configures the container and both codecs and opens the output.
/// @param encoder Handle created by `create`.
/// @param settings Output path and frame geometry; the path is borrowed for
/// the call only.
/// @return True when the output is open and ready for samples. A handle
/// without a platform encoder, an already open handle, an empty path or a
/// non-positive dimension or frame rate returns false with the error latched.
bool mano_encoder_open(mano_encoder_t *encoder,
                       const mano_encoder_config_t *settings);

/// Encodes one frame, timed from the frame index and rate.
/// @param rgba Tightly packed top-left RGBA8 rows, `width * height` pixels.
/// @return False when the handle is closed, cancelled, finished or the encoder
/// rejects the frame.
bool mano_encoder_write_video(mano_encoder_t *encoder, const uint8_t *rgba);

/// Encodes interleaved 48 kHz stereo 16-bit samples, split into chunks the
/// platform encoder accepts.
/// @param pcm Interleaved samples.
/// @param frames Number of stereo frames in `pcm`; zero succeeds untouched.
/// @return False when the handle is closed, cancelled, finished or the encoder
/// rejects the samples.
bool mano_encoder_write_audio(mano_encoder_t *encoder, const int16_t *pcm,
                              size_t frames);

/// Flushes the encoders and closes the file.
/// @return True when the output was finalized without any recorded failure.
bool mano_encoder_finish(mano_encoder_t *encoder);

/// Stops encoding and removes the partial output; a finished or already
/// cancelled handle is untouched, and NULL is a no-op.
void mano_encoder_cancel(mano_encoder_t *encoder);

/// @return The first failure latched since the handle was created, or
/// `MANO_ENCODER_FAILURE_NONE`; NULL reports none.
mano_encoder_failure_t mano_encoder_error(const mano_encoder_t *encoder);

#endif // MANO_ENGINE_VIDEO_ENCODER_H
