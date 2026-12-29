#ifndef MANO_ENGINE_GPU_D3D11_COMMON_H
#define MANO_ENGINE_GPU_D3D11_COMMON_H

#if defined(_WIN32)

/// Releases one COM interface pointer and clears it, so a second release
/// cannot happen. C has no destructors, so every COM pointer is unwound by an
/// explicit call on each path; the macro keeps the null check and the clear in
/// one place.
#define MANO_D3D11_RELEASE(object)                                             \
    do {                                                                       \
        if ((object) != NULL) {                                                \
            (object)->lpVtbl->Release(object);                                 \
            (object) = NULL;                                                   \
        }                                                                      \
    } while (0)

/// The COM out-parameter ABI: callees fill a `void **` that aliases the typed
/// interface pointer slot. The cast lives in one macro so every call site
/// reads the same way.
#define MANO_D3D11_COM_OUT(slot) ((void **)(slot))

#endif // defined(_WIN32)

#endif // MANO_ENGINE_GPU_D3D11_COMMON_H
