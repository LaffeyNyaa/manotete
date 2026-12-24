#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_DECODE_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_DECODE_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

namespace manotete::engine::core {
class task_pool;
}

namespace manotete::engine::media {
class audio;
struct clip;
} // namespace manotete::engine::media

namespace manotete::game::recording::playback_detail {
/// Decoded voice clips by file path, bounded so a replay never holds every
/// utterance of a long recording in memory.
class voice_clip_cache {
  public:
    voice_clip_cache();
    ~voice_clip_cache();

    voice_clip_cache(const voice_clip_cache &) = delete;
    voice_clip_cache &operator=(const voice_clip_cache &) = delete;
    voice_clip_cache(voice_clip_cache &&) = delete;
    voice_clip_cache &operator=(voice_clip_cache &&) = delete;

    std::shared_ptr<const engine::media::clip> find(const std::string &path);

    void insert(const std::string &path,
                std::shared_ptr<const engine::media::clip> clip);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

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

class playback_decode {
  public:
    /// Queues one decode on the worker pool; false when the pool already shut
    /// down and took no job.
    static bool
    submit_voice_decode(engine::core::task_pool &workers,
                        const std::shared_ptr<voice_decode_sink> &sink,
                        std::size_t event, std::uint64_t epoch,
                        std::string path, bool for_seek,
                        std::uint64_t offset_ms, bool history = false,
                        std::uint32_t utterance = 0);
};

/// Takes every finished decode at once, so the caller dispatches them without
/// holding the sink lock.
std::deque<std::shared_ptr<voice_decode_result>>
take_decode_results(const std::shared_ptr<voice_decode_sink> &sink);

/// Puts decodes the caller did not consume back into the sink.
void append_decode_results(
    const std::shared_ptr<voice_decode_sink> &sink,
    const std::deque<std::shared_ptr<voice_decode_result>> &results);
} // namespace manotete::game::recording::playback_detail

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_DECODE_H
