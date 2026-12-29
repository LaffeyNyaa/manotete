#ifndef MANO_ENGINE_VIDEO_ENCODER_BASE_TYPES_H
#define MANO_ENGINE_VIDEO_ENCODER_BASE_TYPES_H

#include <stdint.h>

/// One video frame and its presentation timing in the platform's tick base.
typedef struct mano_frame_request {
    const uint8_t *rgba;
    int64_t timestamp;
    int64_t duration;
} mano_frame_request_t;

#endif // MANO_ENGINE_VIDEO_ENCODER_BASE_TYPES_H
