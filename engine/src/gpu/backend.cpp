#include "manotete/engine/gpu/backend.h"

#include <cstdint>

#include "manotete/engine/gpu/renderer_types.h"

namespace manotete::engine::gpu {
void backend::clear_crossfade(std::uintptr_t fallback_handle) {
    bind_texture({.slot = crossfade_slot, .handle = fallback_handle});
    set_crossfade({});
}
} // namespace manotete::engine::gpu
