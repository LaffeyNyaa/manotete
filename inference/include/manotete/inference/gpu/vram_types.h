#ifndef MANOTETE_INFERENCE_GPU_VRAM_TYPES_H
#define MANOTETE_INFERENCE_GPU_VRAM_TYPES_H

#include <cstddef>

namespace manotete::inference::gpu {
struct vram {
    std::size_t free_bytes;
    std::size_t total_bytes;
};
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_VRAM_TYPES_H
