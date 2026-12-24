#include "manotete/inference/gpu/dxgi_common.h"

#ifdef _WIN32

namespace manotete::inference::gpu {
const IID &dxgi_adapter::iid(dxgi_interface which) {
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlanguage-extension-token"
#endif

    switch (which) {
    case dxgi_interface::Device:
        return __uuidof(IDXGIDevice);
    case dxgi_interface::Adapter1:
        return __uuidof(IDXGIAdapter1);
    case dxgi_interface::Factory1:
        return __uuidof(IDXGIFactory1);
    case dxgi_interface::Adapter3:
        return __uuidof(IDXGIAdapter3);
    }

    return __uuidof(IDXGIDevice);

#ifdef __clang__
#pragma clang diagnostic pop
#endif
}

IDXGIAdapter1 *dxgi_adapter::best() {
    IDXGIFactory1 *factory = nullptr;

    if (CreateDXGIFactory1(
            dxgi_adapter::iid(dxgi_interface::Factory1),
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
            reinterpret_cast<void **>(&factory)) != S_OK) {
        return nullptr;
    }

    IDXGIAdapter1 *best = nullptr;
    SIZE_T best_memory = 0;

    for (UINT index = 0;; ++index) {
        IDXGIAdapter1 *adapter = nullptr;

        if (factory->EnumAdapters1(index, &adapter) != S_OK) {
            break;
        }

        DXGI_ADAPTER_DESC1 desc{};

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
    return best;
}
} // namespace manotete::inference::gpu

#endif
