#ifndef MANOTETE_GAME_RECORDING_RECORDER_INTERNAL_TYPES_H
#define MANOTETE_GAME_RECORDING_RECORDER_INTERNAL_TYPES_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "manotete/game/recording/recorder_assets.h"

namespace manotete::game::recording {
/// One voice utterance being assembled from streamed chunks.
struct voice_assembly {
    std::vector<std::int16_t> samples;
    std::uint32_t sample_rate = 0;
    std::optional<std::int32_t> scene;
    std::uint64_t start_ms = 0;
    bool started = false;
};

/// One assembled utterance handed to the encoder on a worker.
struct voice_job {
    std::vector<std::int16_t> samples;
    std::uint32_t speaker = 0;
    std::optional<std::int32_t> scene;
    std::uint32_t utterance = 0;
    std::uint32_t sample_rate = 0;
    std::uint64_t start_ms = 0;
    std::string file;
};

/// One copied asset waiting for a worker. Its strings sit behind the shared
/// pointer the closure captures because a closure the pool copies must not be
/// able to throw: only the worker body has a handler.
struct asset_job {
    std::string directory;
    recorder_detail::asset_copy copy;
};

/// The library pair one background prune reads, carried the same way.
struct prune_job {
    std::string root;
    std::string keep_directory;
};
} // namespace manotete::game::recording

#endif // MANOTETE_GAME_RECORDING_RECORDER_INTERNAL_TYPES_H
