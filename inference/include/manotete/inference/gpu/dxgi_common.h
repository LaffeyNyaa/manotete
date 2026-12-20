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

/// Returns the IID of one of the interfaces above.
const IID &dxgi_iid(dxgi_interface which);

/// Creates a DXGI factory and returns the non-software adapter with the most
/// dedicated video memory, or nullptr when none exists. The caller releases
/// the adapter.
IDXGIAdapter1 *dxgi_best_adapter();
#endif
} // namespace manotete::inference::gpu

#endif // MANOTETE_INFERENCE_GPU_DXGI_COMMON_H
