#ifndef MANO_ENGINE_MEDIA_AUDIO_RESULT_TYPES_H
#define MANO_ENGINE_MEDIA_AUDIO_RESULT_TYPES_H

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/stereo_clip.h"

/// Result of a fallible decode that produces a mono clip; `value` is NULL on
/// failure and the caller owns it on success.
typedef struct mano_clip_result {
    mano_status_t status;
    mano_clip_t *value;
} mano_clip_result_t;

/// Result of a fallible decode that produces a stereo clip; `value` is NULL on
/// failure and the caller owns it on success.
typedef struct mano_stereo_clip_result {
    mano_status_t status;
    mano_stereo_clip_t *value;
} mano_stereo_clip_result_t;

/// Result of a fallible float computation, such as a loudness scan.
typedef struct mano_audio_float_result {
    mano_status_t status;
    float value;
} mano_audio_float_result_t;

#endif // MANO_ENGINE_MEDIA_AUDIO_RESULT_TYPES_H
