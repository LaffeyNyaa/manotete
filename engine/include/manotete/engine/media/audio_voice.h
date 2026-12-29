#ifndef MANO_ENGINE_MEDIA_AUDIO_VOICE_H
#define MANO_ENGINE_MEDIA_AUDIO_VOICE_H

#include <stdint.h>

/// Per-frame smoothing applied to one voice's stereo gains.
#define MANO_VOICE_GAIN_SMOOTHING 0.25F

/// Names one utterance of one speaker; the two ids share a type and always
/// arrive together, so one swapped pair would silently re-route a voice.
typedef struct mano_voice_identity {
    uint32_t speaker;
    uint32_t utterance;
} mano_voice_identity_t;

#endif // MANO_ENGINE_MEDIA_AUDIO_VOICE_H
