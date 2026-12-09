#pragma once

#include <guiddef.h>

namespace manotete::engine::gpu::d3d11_detail {

/** Releases a COM-style resource and clears the pointer, so a second release
    cannot happen. */
template <typename T> void release(T *&pointer) {
    if (pointer != nullptr) {
        pointer->Release();
        pointer = nullptr;
    }
}

/** The interface id of `Interface`, kept in one place so the D3D11 sources do
    not each carry the `__uuidof` language extension guard. */
template <typename Interface> const IID &iid_of() {
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlanguage-extension-token"
#endif

    return __uuidof(Interface);

#if defined(__clang__)
#pragma clang diagnostic pop
#endif
}

} // namespace manotete::engine::gpu::d3d11_detail
