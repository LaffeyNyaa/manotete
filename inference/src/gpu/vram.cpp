#include "manotete/inference/gpu/vram.h"

#include <algorithm>
#include <cstddef>
#include <optional>

#ifdef _WIN32
#define NOMINMAX
#include <dxgi1_4.h>
#include <windows.h>
#endif

namespace manotete::inference::gpu {
namespace {
#ifdef _WIN32

template <typename Interface> const IID &iid_of() {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlanguage-extension-token"
    return __uuidof(Interface);
#pragma clang diagnostic pop
}

bool vram_adapter(IDXGIAdapter1 **out_adapter) {
    IDXGIFactory1 *factory = nullptr;

    if (CreateDXGIFactory1(
            iid_of<IDXGIFactory1>(),
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
            reinterpret_cast<void **>(&factory)) != S_OK) {
        return false;
    }

    IDXGIAdapter1 *best = nullptr;
    std::size_t best_memory = 0;

    for (UINT index = 0;; ++index) {
        IDXGIAdapter1 *adapter = nullptr;

        if (factory->EnumAdapters1(index, &adapter) != S_OK) {
            break;
        }

        DXGI_ADAPTER_DESC1 desc;

        const bool usable =
            adapter->GetDesc1(&desc) == S_OK &&
            (desc.Flags & static_cast<UINT>(DXGI_ADAPTER_FLAG_SOFTWARE)) == 0;

        if (usable && desc.DedicatedVideoMemory > best_memory) {
            if (best != nullptr) {
                best->Release();
            }

            best = adapter;
            best_memory = desc.DedicatedVideoMemory;
            adapter = nullptr;
        }

        if (adapter != nullptr) {
            adapter->Release();
        }
    }

    factory->Release();

    if (best == nullptr) {
        return false;
    }

    *out_adapter = best;
    return true;
}

#endif
} // namespace

#ifdef _WIN32

std::optional<vram> probe_vram() {
    IDXGIAdapter1 *adapter = nullptr;

    if (!vram_adapter(&adapter)) {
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
            iid_of<IDXGIAdapter3>(),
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

std::optional<vram> probe_vram() { return std::nullopt; }

#endif

std::size_t vram_usable(const vram &usage) {
    if (usage.free_bytes <= reserve_bytes) {
        return 0;
    }

    return usage.free_bytes - reserve_bytes;
}
} // namespace manotete::inference::gpu
