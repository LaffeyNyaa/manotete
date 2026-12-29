#ifndef MANO_ENGINE_MEDIA_AUDIO_TYPES_H
#define MANO_ENGINE_MEDIA_AUDIO_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/media/voice_reverb_types.h"

/// Borrowed mono float samples and their rate; bundling them keeps a frame
/// count from being passed where a sample rate belongs.
typedef struct mano_mono_pcm {
    const float *samples;
    size_t sample_count;
    int sample_rate;
} mano_mono_pcm_t;

/// Left and right channel gains for one voice source.
typedef struct mano_voice_gains {
    float left;
    float right;
} mano_voice_gains_t;

/// Where a listener stands and which way it faces. `context` is an opaque
/// token the mixer never reads, only hands back to the voice rule.
typedef struct mano_voice_listener {
    float position[3];
    float yaw;
    uint64_t context;
} mano_voice_listener_t;

/// Where one voice source stands, beside the same opaque token a listener
/// carries.
typedef struct mano_voice_pose {
    float position[3];
    uint64_t context;
} mano_voice_pose_t;

/// What one voice should sound like to one listener: its stereo gains and the
/// reverberation unit it is sent to.
typedef struct mano_voice_acoustics {
    mano_voice_gains_t gains;
    mano_reverb_send_t send;
} mano_voice_acoustics_t;

/// The audible rule of one utterance, asked once per mix frame for every voice
/// the mixer holds; it must be a pure function of its two arguments and its
/// borrowed `user` pointer.
typedef mano_voice_acoustics_t (*mano_voice_rule_fn_t)(
    const mano_voice_pose_t *source, const mano_voice_listener_t *listener,
    void *user);

/// One installed voice rule; a NULL `function` falls back to a centered voice
/// at the listener sent dry.
typedef struct mano_voice_rule {
    mano_voice_rule_fn_t function;
    void *user;
} mano_voice_rule_t;

#endif // MANO_ENGINE_MEDIA_AUDIO_TYPES_H
