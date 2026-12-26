#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_DECODE_TYPES_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_DECODE_TYPES_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>

namespace manotete::engine::media {
struct clip;
} // namespace manotete::engine::media

namespace manotete::game::recording::playback_detail {
class voice_clip_cache;

/// One finished voice decode; the timeline and the history panel both collect
/// these from the shared sink.
struct voice_decode_result {
    bool ok = false;

    /// The clip was trimmed for playback at the seek target already.
    bool for_seek = false;

    /// This decode serves the history panel rather than the timeline.
    bool history = false;

    std::size_t event = 0;
    std::uint64_t epoch = 0;
    std::uint32_t utterance = 0;
    std::shared_ptr<const engine::media::clip> clip;
};

/// What the workers deposit and the main thread collects.
struct voice_decode_sink {
    std::mutex mutex;
    std::deque<std::shared_ptr<voice_decode_result>> results;
    std::shared_ptr<voice_clip_cache> cache;
};
} // namespace manotete::game::recording::playback_detail

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_DECODE_TYPES_H
