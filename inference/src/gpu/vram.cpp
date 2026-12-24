#include "manotete/inference/gpu/vram.h"

#include <algorithm>
#include <cstddef>
#include <optional>

#ifdef _WIN32
#define NOMINMAX
#include <dxgi1_4.h>
#include <windows.h>
#endif

#include "manotete/inference/gpu/dxgi_common.h"

namespace manotete::inference::gpu {
#ifdef _WIN32

std::optional<vram> vram_probe::probe() {
    IDXGIAdapter1 *adapter = dxgi_adapter::best();

    if (adapter == nullptr) {
        return std::nullopt;
    }

    DXGI_ADAPTER_DESC1 desc;

    if (adapter->GetDesc1(&desc) != S_OK || desc.DedicatedVideoMemory == 0) {
        adapter->Release();
        return std::nullopt;
    }

    const std::size_t total_bytes = desc.DedicatedVideoMemory;
    std::size_t free_bytes = total_bytes;
    IDXGIAdapter3 *adapter3 = nullptr;

    if (adapter->QueryInterface(
            dxgi_adapter::iid(dxgi_interface::Adapter3),
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
            reinterpret_cast<void **>(&adapter3)) == S_OK) {
        DXGI_QUERY_VIDEO_MEMORY_INFO info;

        if (adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL,
                                           &info) == S_OK) {
            free_bytes =
                info.CurrentUsage < info.Budget
                    ? static_cast<std::size_t>(info.Budget - info.CurrentUsage)
                    : 0;

            free_bytes = std::min(free_bytes, total_bytes);
        }

        adapter3->Release();
    }

    adapter->Release();

    return vram{.free_bytes = free_bytes, .total_bytes = total_bytes};
}

#else

std::optional<vram> vram_probe::probe() { return std::nullopt; }

#endif

std::size_t vram_usable(const vram &usage) {
    if (usage.free_bytes <= reserve_bytes) {
        return 0;
    }

    return usage.free_bytes - reserve_bytes;
}
} // namespace manotete::inference::gpu
