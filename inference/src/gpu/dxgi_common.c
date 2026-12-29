// INITGUID must precede every SDK header so DEFINE_GUID emits the IIDs this
// translation unit owns; the module links d3d11 and dxgi alone without
// uuid.lib.
#define INITGUID

#include "manotete/inference/gpu/dxgi_common.h"

#ifdef _WIN32

#include <stdbool.h>
#include <string.h>

const IID *mano_infer_dxgi_iid(mano_infer_dxgi_interface_t which) {
    switch (which) {
    case MANO_INFER_DXGI_DEVICE:
        return &IID_IDXGIDevice;
    case MANO_INFER_DXGI_ADAPTER1:
        return &IID_IDXGIAdapter1;
    case MANO_INFER_DXGI_FACTORY1:
        return &IID_IDXGIFactory1;
    case MANO_INFER_DXGI_ADAPTER3:
        return &IID_IDXGIAdapter3;
    }

    return &IID_IDXGIDevice;
}

IDXGIAdapter1 *mano_infer_dxgi_best_adapter(void) {
    IDXGIFactory1 *factory = NULL;
    IDXGIAdapter1 *best = NULL;
    SIZE_T best_memory = 0U;

    if (FAILED(CreateDXGIFactory1(mano_infer_dxgi_iid(MANO_INFER_DXGI_FACTORY1),
                                  (void **)&factory))) {
        return NULL;
    }

    for (UINT index = 0U;; ++index) {
        IDXGIAdapter1 *adapter = NULL;

        if (FAILED(factory->lpVtbl->EnumAdapters1(factory, index, &adapter))) {
            break;
        }

        DXGI_ADAPTER_DESC1 desc;
        memset(&desc, 0, sizeof(desc));

        const bool usable =
            SUCCEEDED(adapter->lpVtbl->GetDesc1(adapter, &desc)) &&
            (desc.Flags & (UINT)DXGI_ADAPTER_FLAG_SOFTWARE) == 0U;

        if (usable && desc.DedicatedVideoMemory > best_memory) {
            if (best != NULL) {
                (void)best->lpVtbl->Release(best);
            }

            best = adapter;
            best_memory = desc.DedicatedVideoMemory;
            adapter = NULL;
        }

        if (adapter != NULL) {
            (void)adapter->lpVtbl->Release(adapter);
        }
    }

    (void)factory->lpVtbl->Release(factory);
    return best;
}

#endif
