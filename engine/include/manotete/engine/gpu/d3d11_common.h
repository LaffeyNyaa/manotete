#ifndef MANOTETE_ENGINE_GPU_D3D11_COMMON_H
#define MANOTETE_ENGINE_GPU_D3D11_COMMON_H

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

/** The COM out-parameter ABI: callees fill a `void **` that aliases the typed
    interface pointer slot, so the cast lives in exactly one place. */
template <typename T> void **com_out(T **pointer) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) -- COM ABI
    return reinterpret_cast<void **>(pointer);
}

/** The interface id of `Interface`, kept in one place so the D3D11 sources do
    not each carry the `__uuidof` language extension guard. */
template <typename Interface> const IID &iid_of() {
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlanguage-extension-token"
#endif

    return __uuidof(Interface);

#ifdef __clang__
#pragma clang diagnostic pop
#endif
}
} // namespace manotete::engine::gpu::d3d11_detail

#endif // MANOTETE_ENGINE_GPU_D3D11_COMMON_H
