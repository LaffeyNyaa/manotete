#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_HISTORY_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_HISTORY_H

#include <cstdint>
#include <memory>
#include <string>

#include "manotete/game/recording/playback_decode.h"

namespace manotete::engine::core {
class task_pool;
}

namespace manotete::engine::media {
class audio;
}

namespace manotete::game::recording {
struct replay_source;
}

namespace manotete::game::recording::playback_detail {
/** One history utterance of a replay: it decodes the recorded clip on the
    worker pool and sounds it centered and dry, owning a separate engine token
    from the timeline so stopping one never touches the other. */
class playback_history {
  public:
    playback_history(engine::core::task_pool &workers,
                     engine::media::audio *audio, std::string directory,
                     std::shared_ptr<voice_decode_sink> sink);

    ~playback_history();

    playback_history(const playback_history &) = delete;
    playback_history &operator=(const playback_history &) = delete;
    playback_history(playback_history &&) = delete;
    playback_history &operator=(playback_history &&) = delete;

    /** Indexes the recorded voice of every utterance in the loaded recording.
     */
    void attach(std::shared_ptr<const replay_source> source);

    /** Whether one recorded utterance exists in the package; a line without
        utterance ids, or with a removed voice file, cannot play. */
    [[nodiscard]] bool available(std::uint32_t utterance) const;

    /** Decodes the utterance as needed, replacing any history utterance already
        playing. */
    void play(std::uint32_t utterance);

    /** Stops the history utterance without touching the timeline's voices. */
    void stop();

    /** True while a history utterance sounds or waits for its decode. */
    [[nodiscard]] bool playing() const;

    /** Consumes one finished decode that belongs to the history panel. */
    void accept(voice_decode_result &result);

    /** Clears the utterance once its clip ends. */
    void advance(std::uint64_t now);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::recording::playback_detail

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_HISTORY_H
