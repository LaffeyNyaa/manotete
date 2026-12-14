#ifndef MANOTETE_INFERENCE_GPU_VRAM_H
#define MANOTETE_INFERENCE_GPU_VRAM_H

#include <cstddef>
#include <optional>

namespace manotete::inference::gpu {
struct vram {
    std::size_t free_bytes;
    std::size_t total_bytes;
};

/** Device bytes kept for the renderer and never claimed by inference. */
inline constexpr std::size_t reserve_bytes =
    static_cast<std::size_t>(256) * 1024 * 1024;

/** Probes the fastest dedicated adapter; empty when unavailable. */
std::optional<vram> probe_vram();

/** Usable bytes after the renderer reserve. */
std::size_t vram_usable(const vram &usage);
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_VRAM_H
