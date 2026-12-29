#include "manotete/inference/gpu/vram.h"

#include <stdbool.h>
#include <stddef.h>

#ifdef _WIN32
#define NOMINMAX
#include <d3d11.h>
#include <dxgi.h>
#include <dxgi1_4.h>
#include <windows.h>
#endif

#include "manotete/inference/gpu/dxgi_common.h"

bool mano_vram_probe(mano_vram_t *usage) {
    if (usage == NULL) {
        return false;
    }

    usage->free_bytes = 0U;
    usage->total_bytes = 0U;

#ifdef _WIN32
    IDXGIAdapter1 *adapter = mano_infer_dxgi_best_adapter();

    if (adapter == NULL) {
        return false;
    }

    DXGI_ADAPTER_DESC1 desc;

    if (FAILED(adapter->lpVtbl->GetDesc1(adapter, &desc)) ||
        desc.DedicatedVideoMemory == 0U) {
        (void)adapter->lpVtbl->Release(adapter);
        return false;
    }

    const size_t total_bytes = (size_t)desc.DedicatedVideoMemory;
    size_t free_bytes = total_bytes;
    IDXGIAdapter3 *adapter3 = NULL;

    if (SUCCEEDED(adapter->lpVtbl->QueryInterface(
            adapter, mano_infer_dxgi_iid(MANO_INFER_DXGI_ADAPTER3),
            (void **)&adapter3))) {
        DXGI_QUERY_VIDEO_MEMORY_INFO info;

        if (SUCCEEDED(adapter3->lpVtbl->QueryVideoMemoryInfo(
                adapter3, 0U, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) {
            free_bytes = info.CurrentUsage < info.Budget
                             ? (size_t)(info.Budget - info.CurrentUsage)
                             : 0U;

            if (free_bytes > total_bytes) {
                free_bytes = total_bytes;
            }
        }

        (void)adapter3->lpVtbl->Release(adapter3);
    }

    (void)adapter->lpVtbl->Release(adapter);
    usage->free_bytes = free_bytes;
    usage->total_bytes = total_bytes;
    return true;
#else
    return false;
#endif
}

size_t mano_vram_usable(mano_vram_t usage) {
    if (usage.free_bytes <= MANO_VRAM_RESERVE_BYTES) {
        return 0U;
    }

    return usage.free_bytes - MANO_VRAM_RESERVE_BYTES;
}
