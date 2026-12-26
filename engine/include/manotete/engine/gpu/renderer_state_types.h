#ifndef MANOTETE_ENGINE_GPU_RENDERER_STATE_TYPES_H
#define MANOTETE_ENGINE_GPU_RENDERER_STATE_TYPES_H

#include <cstdint>

#include "manotete/engine/gpu/renderer_types.h"

namespace manotete::engine::gpu {
/// One live texture's renderer-side identity and its backend view handle.
struct texture_slot {
    texture_id id = texture_none;
    std::uintptr_t handle = 0;
    int width = 0;
    int height = 0;
    texture_format format = texture_format::Rgba8;
};
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_RENDERER_STATE_TYPES_H
