#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mano::engine::core {
class task_pool;
}

namespace mano::engine::media {
class audio;
}

namespace mano::game::play {
struct room;
}

namespace mano::game::recording {

struct replay_source;

/** The voice track of one replay: it decodes recorded utterances ahead of their
    start on the playback's worker pool, keeps a bounded cache of clips so a
    seek does not decode the same file again, and starts them on the main
    thread. */
class playback_audio {
  public:
    /** `workers` must outlive the object; a null `audio` disables voice output
        but keeps decoding and scheduling working. */
    playback_audio(engine::core::task_pool &workers,
                   engine::media::audio *audio, std::string directory);

    ~playback_audio();

    playback_audio(const playback_audio &) = delete;
    playback_audio &operator=(const playback_audio &) = delete;

    /** Hands over the loaded recording; the first call enables scheduling. */
    void attach(std::shared_ptr<const replay_source> source);

    /** Collects finished decodes and starts the voices whose turn came.
        `next_event` is the first journal event the room derivation has not
        applied yet. */
    void update(const play::room &room, std::uint64_t time_ms,
                std::size_t next_event);

    /** Starts the voices still sounding at a seek target; `next_event` resets
        the applied-event cursor to the newly derived room. */
    void resume(const play::room &room, std::uint64_t time_ms,
                const std::vector<std::size_t> &voices, std::size_t next_event);

    /** Discards every schedule and stops the audible voices this track
        started, remembering how far the room derivation has applied the
        journal. Voices a later track started are left sounding. */
    void stop(std::size_t next_event);

    /** True while a seek still waits for a clip it must start. */
    bool busy() const;

    /** True while the playhead is before the end of a scheduled voice. */
    bool active(std::uint64_t time_ms) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::game::recording
