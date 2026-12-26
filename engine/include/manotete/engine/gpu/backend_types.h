#ifndef MANOTETE_ENGINE_GPU_BACKEND_TYPES_H
#define MANOTETE_ENGINE_GPU_BACKEND_TYPES_H

#include <cstdint>

namespace manotete::engine::gpu {
/// One pixel-shader texture binding: the slot it fills and the view handle it
/// carries.
struct texture_binding {
    std::uint32_t slot = 0;
    std::uintptr_t handle = 0;
};
} // namespace manotete::engine::gpu

#endif // MANOTETE_ENGINE_GPU_BACKEND_TYPES_H
