#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_TIMELINE_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_TIMELINE_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "manotete/game/recording/playback_decode.h"

namespace manotete::engine::core {
class task_pool;
}

namespace manotete::engine::media {
class audio;
}

namespace manotete::game::play {
struct room;
}

namespace manotete::game::recording {
struct replay_source;
}

namespace manotete::game::recording::playback_detail {
/// Schedules the recorded voices of one timeline: it decodes ahead of the
/// playhead on the worker pool, keeps finished clips until their recorded
/// start, and starts them on the main thread.
class playback_timeline {
  public:
    /// `workers` must outlive the object; `owner` is the token that stops the
    /// voices this track started.
    playback_timeline(engine::core::task_pool &workers,
                      engine::media::audio *audio, std::string directory,
                      std::shared_ptr<voice_decode_sink> sink,
                      const void *owner);

    ~playback_timeline();

    playback_timeline(const playback_timeline &) = delete;
    playback_timeline &operator=(const playback_timeline &) = delete;
    playback_timeline(playback_timeline &&) = delete;
    playback_timeline &operator=(playback_timeline &&) = delete;

    /// Hands over the loaded recording; from then on the voices follow the
    /// start times the recording stored, never a later journal stamp.
    void attach(std::shared_ptr<const replay_source> source);

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    /// Preloads and starts the voices the playhead reached.
    void update(const play::room &room, std::uint64_t time_ms);

    /// Starts the voices still sounding at a seek target and schedules the rest
    /// after it; `voices` comes from `voices_at`.
    void resume(const play::room &room, std::uint64_t time_ms,
                const std::vector<std::size_t> &voices);

    /// Consumes one finished decode that belongs to the timeline.
    void accept(voice_decode_result &result, const play::room &room,
                std::uint64_t time_ms);

    /// Discards every schedule a seek or a stop invalidated.
    void stop();

    /// True while a seek still waits for a clip it must start.
    [[nodiscard]] bool busy() const;

    /// True while the playhead is inside a voice's recorded window.
    [[nodiscard]] bool active(std::uint64_t time_ms) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::recording::playback_detail

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_TIMELINE_H
