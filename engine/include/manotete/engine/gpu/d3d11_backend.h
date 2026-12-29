#ifndef MANO_ENGINE_GPU_D3D11_BACKEND_H
#define MANO_ENGINE_GPU_D3D11_BACKEND_H

#if defined(_WIN32)

#include "manotete/engine/gpu/backend.h"

/// The Direct3D 11 backend table, defined in `d3d11_backend.c`. The device,
/// the states and the renderer state live behind the opaque state pointer the
/// table's `create` returns; `backend_d3d11.c` selects this table on Windows
/// through `mano_backend_platform_ops` and nothing else reaches it directly.
extern const mano_backend_ops_t mano_d3d11_ops;

#endif // defined(_WIN32)

#endif // MANO_ENGINE_GPU_D3D11_BACKEND_H
