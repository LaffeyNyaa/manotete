#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_AUDIO_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_AUDIO_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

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

/// The voice track of one replay: it decodes recorded utterances ahead of their
/// recorded start on the playback's worker pool, keeps a bounded cache of clips
/// so a seek does not decode the same file again, and starts them on the main
/// thread.
class playback_audio {
  public:
    /// `workers` must outlive the object; a null `audio` disables voice output
    /// but keeps decoding and scheduling working.
    playback_audio(engine::core::task_pool &workers,
                   engine::media::audio *audio, std::string directory);

    ~playback_audio();

    playback_audio(const playback_audio &) = delete;
    playback_audio &operator=(const playback_audio &) = delete;
    playback_audio(playback_audio &&) = delete;
    playback_audio &operator=(playback_audio &&) = delete;

    /// Hands over the loaded recording; from then on the voices follow the
    /// start times the recording stored, never a later journal stamp.
    void attach(std::shared_ptr<const replay_source> source);

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    /// Collects finished decodes and starts the voices the playhead reached.
    void update(const play::room &room, std::uint64_t time_ms);

    /// Starts the voices still sounding at a seek target and schedules the rest
    /// after it; `voices` comes from `voices_at`.
    void resume(const play::room &room, std::uint64_t time_ms,
                const std::vector<std::size_t> &voices);

    /// Discards every schedule and stops the audible voices this track
    /// started. Voices a later track started are left sounding.
    void stop();

    /// True while a seek still waits for a clip it must start.
    [[nodiscard]] bool busy() const;

    /// True while the playhead is inside a voice's recorded window.
    [[nodiscard]] bool active(std::uint64_t time_ms) const;

    /// Whether one recorded utterance of a history line exists in the package;
    /// a line without utterance ids, or with a removed voice file, cannot play.
    /// The panel asks on every frame, so the file check ran on the loading
    /// worker and this only reads its result.
    [[nodiscard]] bool history_available(std::uint32_t utterance) const;

    /// Decodes the utterance on the worker pool as needed and sounds it
    /// centered and dry, replacing any history utterance already playing.
    void play_history(std::uint32_t utterance);

    /// Stops the history utterance without touching the timeline's voices.
    void stop_history();

    /// True while a history utterance sounds or waits for its decode.
    [[nodiscard]] bool history_playing() const;

    /// Collects history decodes when the timeline is not pumping them, then
    /// advances the utterance.
    void pump_history(std::uint64_t now_ms);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_AUDIO_H
