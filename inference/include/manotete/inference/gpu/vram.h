#ifndef MANOTETE_INFERENCE_GPU_VRAM_H
#define MANOTETE_INFERENCE_GPU_VRAM_H

#include <cstddef>
#include <optional>

#include "manotete/inference/gpu/vram_types.h"

namespace manotete::inference::gpu {
/// Device bytes kept for the renderer and never claimed by inference.
inline constexpr std::size_t reserve_bytes =
    static_cast<std::size_t>(256) * 1024 * 1024;

/// Queries video memory of the fastest dedicated adapter.
class vram_probe {
  public:
    /// @return The adapter's free and total bytes, or std::nullopt when no
    /// dedicated adapter is available.
    [[nodiscard]] static std::optional<vram> probe();
};

/// @return Usable bytes after subtracting the renderer reserve.
std::size_t vram_usable(const vram &usage);
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_VRAM_H
