#ifndef MANO_INFERENCE_GPU_DXGI_COMMON_H
#define MANO_INFERENCE_GPU_DXGI_COMMON_H

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <d3d11.h>
#include <dxgi.h>
#include <dxgi1_4.h>
#include <windows.h>
#endif

#include "manotete/inference/gpu/dxgi_common_types.h"

#ifdef _WIN32

/// @param which Interface to resolve.
/// @return The IID of one of the interfaces above.
const IID *mano_infer_dxgi_iid(mano_infer_dxgi_interface_t which);

/// @return The non-software adapter with the most dedicated video memory, or
/// NULL when none exists; the caller releases it.
IDXGIAdapter1 *mano_infer_dxgi_best_adapter(void);

#endif

#endif // MANO_INFERENCE_GPU_DXGI_COMMON_H
