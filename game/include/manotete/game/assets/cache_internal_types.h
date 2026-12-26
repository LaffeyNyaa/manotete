#ifndef MANOTETE_GAME_ASSETS_CACHE_INTERNAL_TYPES_H
#define MANOTETE_GAME_ASSETS_CACHE_INTERNAL_TYPES_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/media/image.h"

namespace manotete::game::assets {
/// One cached path's upload state: the texture in view, and how often it may
/// still be retried after a failed decode.
struct asset_entry {
    engine::gpu::texture_id texture = engine::gpu::texture_none;
    std::uint8_t attempts = 0;
    bool queued = false;
    std::uint64_t retry_ticks = 0;
    std::uint32_t serial = 0;
};

/// Hashes the entry key without copying it, so lookups take the view a caller
/// already holds.
struct path_hash {
    using is_transparent = void;

    std::size_t operator()(std::string_view path) const;
};

/// One decode handed to the worker pool: the path, the serial it was queued
/// under and the decoded image the worker fills in.
struct asset_job {
    std::string path;
    std::uint32_t serial = 0;
    engine::media::image image;
    bool ok = false;
};

using asset_job_ptr = std::shared_ptr<asset_job>;
} // namespace manotete::game::assets

#endif // MANOTETE_GAME_ASSETS_CACHE_INTERNAL_TYPES_H
