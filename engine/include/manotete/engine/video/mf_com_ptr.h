#ifndef MANO_ENGINE_VIDEO_MF_COM_PTR_H
#define MANO_ENGINE_VIDEO_MF_COM_PTR_H

/// Releases one COM interface pointer and clears it. C has no destructors to
/// run a smart pointer at scope exit, so every Media Foundation local is
/// unwound by the `goto cleanup` block that calls this macro.
#define MANO_MF_COM_RELEASE(object)                                            \
    do {                                                                       \
        if ((object) != NULL) {                                                \
            (object)->lpVtbl->Release(object);                                 \
            (object) = NULL;                                                   \
        }                                                                      \
    } while (0)

#endif // MANO_ENGINE_VIDEO_MF_COM_PTR_H
