#ifndef MANOTETE_INFERENCE_GPU_DXGI_COMMON_H
#define MANOTETE_INFERENCE_GPU_DXGI_COMMON_H

#include <cstdint>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <dxgi1_4.h>
#include <windows.h>
#endif

namespace manotete::inference::gpu {
#ifdef _WIN32
/// The DXGI interfaces this module resolves by IID.
enum class dxgi_interface : std::uint8_t {
    Device,
    Adapter1,
    Factory1,
    Adapter3,
};

/// Resolves DXGI interfaces and locates the best dedicated adapter.
class dxgi_adapter {
  public:
    /// @param which Interface to resolve.
    /// @return The IID of one of the interfaces above.
    static const IID &iid(dxgi_interface which);

    /// @return The non-software adapter with the most dedicated video memory,
    /// or nullptr when none exists; the caller releases it.
    static IDXGIAdapter1 *best();
};

#endif
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_DXGI_COMMON_H
