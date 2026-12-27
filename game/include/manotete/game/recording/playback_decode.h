#ifndef MANOTETE_GAME_RECORDING_PLAYBACK_DECODE_H
#define MANOTETE_GAME_RECORDING_PLAYBACK_DECODE_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>

#include "manotete/game/recording/playback_decode_types.h"

namespace manotete::engine::core {
class task_pool;
}

namespace manotete::game::recording {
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

    /// Takes every finished decode at once, so the caller dispatches them
    /// without holding the sink lock.
    static std::deque<std::shared_ptr<voice_decode_result>>
    take_decode_results(const std::shared_ptr<voice_decode_sink> &sink);

    /// Puts decodes the caller did not consume back into the sink.
    static void append_decode_results(
        const std::shared_ptr<voice_decode_sink> &sink,
        const std::deque<std::shared_ptr<voice_decode_result>> &results);
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_PLAYBACK_DECODE_H
