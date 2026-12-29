#ifndef MANO_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H
#define MANO_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H

#include <stdbool.h>
#include <stdint.h>

/// Everything a chunk normalizer needs besides its lock: the rate the ramp
/// length is measured at and whether this chunk ends the utterance.
typedef struct mano_normalize_params {
    uint32_t sample_rate;
    bool closing;
} mano_normalize_params_t;

/// Loudness-lock state of one utterance: the gain is measured from its first
/// enough audio and reused for every later chunk. The handle is opaque and
/// owned by the streaming pipeline, one per request.
typedef struct mano_voice_loudness_lock mano_voice_loudness_lock_t;

#endif // MANO_ENGINE_MEDIA_AUDIO_NORMALIZE_TYPES_H
