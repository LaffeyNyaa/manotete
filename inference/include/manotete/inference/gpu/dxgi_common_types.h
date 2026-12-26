#ifndef MANOTETE_INFERENCE_GPU_DXGI_COMMON_TYPES_H
#define MANOTETE_INFERENCE_GPU_DXGI_COMMON_TYPES_H

#include <cstdint>

namespace manotete::inference::gpu {
#ifdef _WIN32
/// The DXGI interfaces this module resolves by IID.
enum class dxgi_interface : std::uint8_t {
    Device,
    Adapter1,
    Factory1,
    Adapter3,
};
#endif
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_DXGI_COMMON_TYPES_H
