#ifndef MANOTETE_ENGINE_MEDIA_VOICE_REVERB_TYPES_H
#define MANOTETE_ENGINE_MEDIA_VOICE_REVERB_TYPES_H

#include <cstdint>

namespace manotete::engine::media {
/// One-pole low-pass state of a voice heard through a wall. Every utterance
/// keeps its own so one voice's filter tail never leaks into another's.
struct wall_filter {
    float state = 0.0F;
};

enum class reverb_send : std::uint8_t {
    Dry,
    Wall,

    /// Muffles the sample like `Wall` while the muffled signal also feeds the
    /// indoor unit, so a voice heard through a wall from an echoing room keeps
    /// that room's reverb instead of losing it with the muffle.
    WallIndoor,

    Indoor,
};

/// The two channels of one voice frame the reverb adds its wet output to;
/// bundled because two adjacent same-typed outputs invite swapping, held by
/// pointer because a POD may not carry reference members.
struct stereo_frame {
    float *left;
    float *right;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_VOICE_REVERB_TYPES_H
