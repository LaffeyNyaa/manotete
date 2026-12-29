#ifndef MANO_INFERENCE_GPU_DXGI_COMMON_TYPES_H
#define MANO_INFERENCE_GPU_DXGI_COMMON_TYPES_H

#include <stdint.h>

#ifdef _WIN32

/// The DXGI interfaces the Windows backend resolves by IID.
typedef enum mano_infer_dxgi_interface {
    MANO_INFER_DXGI_DEVICE = 0,
    MANO_INFER_DXGI_ADAPTER1,
    MANO_INFER_DXGI_FACTORY1,
    MANO_INFER_DXGI_ADAPTER3
} mano_infer_dxgi_interface_t;

#endif

#endif // MANO_INFERENCE_GPU_DXGI_COMMON_TYPES_H
