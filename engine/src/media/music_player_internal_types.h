#ifndef MANOTETE_ENGINE_MEDIA_MUSIC_PLAYER_INTERNAL_TYPES_H
#define MANOTETE_ENGINE_MEDIA_MUSIC_PLAYER_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::engine::media {
/// One resampled stereo frame from the ring.
struct ring_stereo_frame {
    float left = 0.0F;
    float right = 0.0F;
};

/// The start, the end and the seconds of one fade; bundled because three
/// adjacent floats invite passing them in the wrong order.
struct fade_request {
    float from_gain = 0.0F;
    float to_gain = 0.0F;
    float seconds = 0.0F;
};

/// What one `play` call settled on: keep the track that plays or waits, resume
/// the interrupted one, or switch to a freshly decoded ring.
enum class music_action : std::uint8_t { Keep, Resume, Switch };
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_MUSIC_PLAYER_INTERNAL_TYPES_H
