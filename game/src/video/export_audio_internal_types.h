#ifndef MANOTETE_GAME_VIDEO_EXPORT_AUDIO_INTERNAL_TYPES_H
#define MANOTETE_GAME_VIDEO_EXPORT_AUDIO_INTERNAL_TYPES_H

#include <cstdint>

namespace manotete::game::video {
/// The rate both the streaming mix and the decoded music share, so a voice's
/// ratio and its block layout are measured against the same clock.
inline constexpr int export_audio_rate = 48000;

/// How one streaming pass over the soundtrack ended: it wrote every block, or
/// the exporter was cancelled between them.
enum class mix_status : std::uint8_t {
    Finished,
    Cancelled,
};
} // namespace manotete::game::video

#endif // MANOTETE_GAME_VIDEO_EXPORT_AUDIO_INTERNAL_TYPES_H
