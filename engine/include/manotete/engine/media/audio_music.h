#ifndef MANOTETE_ENGINE_MEDIA_AUDIO_MUSIC_H
#define MANOTETE_ENGINE_MEDIA_AUDIO_MUSIC_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "manotete/engine/media/audio.h"

namespace manotete::engine::media {
inline constexpr std::size_t music_ring_frames = 65536;

/// Decoded music shared by its decode thread and the mix callback; the
/// atomics are the only synchronisation between the two.
struct music_ring {
    /// @param frames Ring capacity in stereo frames.
    explicit music_ring(std::size_t frames);

    /// @return Ring capacity in stereo frames.
    std::size_t capacity() const;

    std::vector<float> data;
    std::atomic<std::uint64_t> read{0};
    std::atomic<std::uint64_t> write{0};
    std::atomic<int> sample_rate{0};
    std::atomic<bool> loop{false};
    std::atomic<bool> cancel{false};
    std::atomic<bool> ended{false};
    std::atomic<bool> failed{false};
};

struct music_playback {
    std::shared_ptr<music_ring> stream;
    std::string path;
    double position = 0.0;
    float source_gain = 1.0F;
    bool finished = false;
};

/// A track that waits for the outgoing one to fade out, or the stop that waits
/// for it to fade out and release. Only the mix callback can see the envelope
/// reach silence, so it performs that swap while holding the audio lock; the
/// main thread therefore never waits on the audio clock, and no thread copies
/// or replaces a stream while the mix is reading it.
struct music_request {
    std::shared_ptr<music_ring> stream;
    std::string path;
    float source_gain = 1.0F;
    float fade_seconds = music_fade_seconds;
};

/// The linear envelope applied on top of the music gain: `gain` walks toward
/// `target` by `step` per output frame, so a fade ramps sample by sample
/// instead of stepping once per block and clicking.
struct music_fade {
    float gain = 0.0F;
    float target = 0.0F;
    float step = 0.0F;
};
} // namespace manotete::engine::media

#endif // MANOTETE_ENGINE_MEDIA_AUDIO_MUSIC_H
