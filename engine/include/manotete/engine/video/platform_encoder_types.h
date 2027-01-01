#ifndef MANO_ENGINE_VIDEO_PLATFORM_ENCODER_TYPES_H
#define MANO_ENGINE_VIDEO_PLATFORM_ENCODER_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/video/encoder.h"
#include "manotete/engine/video/encoder_base_types.h"

/// One platform's MP4 writer behind the public encoder, selected at build time
/// so the Media Foundation and MediaCodec code stays out of the shared source
/// file. `create` returns the platform state, or NULL when it cannot allocate;
/// every other entry point receives that state and the encoder handle it
/// belongs to, because the shared timing lives on the handle.
typedef struct {
    void *(*create)(void);
    void (*destroy)(void *state);

    /// @return Ticks per second the platform's sample timestamps use.
    int64_t (*time_base)(void);

    mano_status_t (*do_open)(mano_encoder_t *encoder, void *state,
                             const mano_encoder_config_t *settings);

    mano_status_t (*do_write_video)(mano_encoder_t *encoder, void *state,
                                    const mano_frame_request_t *frame);

    mano_status_t (*do_write_audio)(mano_encoder_t *encoder, void *state,
                                    const int16_t *pcm, size_t frames);

    mano_status_t (*do_finish)(mano_encoder_t *encoder, void *state);
    void (*do_cancel)(mano_encoder_t *encoder, void *state);
} mano_platform_encoder_ops_t;

#endif // MANO_ENGINE_VIDEO_PLATFORM_ENCODER_TYPES_H
