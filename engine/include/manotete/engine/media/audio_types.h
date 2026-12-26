#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_TYPES_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_TYPES_H

#include <array>
#include <cstdint>
#include <span>

#include "manotete/engine/media/voice_reverb_types.h"

namespace manotete::engine::media {
/// Borrowed mono samples and their rate; bundling them keeps a frame count
/// from being passed where a sample rate belongs.
struct mono_pcm {
    std::span<const float> samples;
    int sample_rate = 0;
};

/// Left and right channel gains for one voice source.
struct voice_gains {
    float left = 0.0F;
    float right = 0.0F;
};

/// Where a listener stands and which way it faces. The two travel together to
/// every spatial gain computation, and bundling them keeps a yaw from ever
/// being passed where a position coordinate belongs. `context` is an opaque
/// token: the mixer never reads it, it only hands it back to the voice rule, so
/// a caller can carry whatever extra facts its own rule needs without the mixer
/// naming them.
struct voice_listener {
    std::array<float, 3> position = {};
    float yaw = 0.0F;
    std::uint64_t context = 0;
};

/// Where one voice source stands, beside the same opaque token a listener
/// carries, so source and listener reach the rule with equal footing.
struct voice_pose {
    std::array<float, 3> position = {};
    std::uint64_t context = 0;
};

/// What one voice should sound like to one listener: its stereo gains and the
/// reverberation unit it is sent to.
struct voice_acoustics {
    voice_gains gains;
    reverb_send send = reverb_send::Dry;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_TYPES_H
