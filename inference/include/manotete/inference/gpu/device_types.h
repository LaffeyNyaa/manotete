#ifndef MANO_INFERENCE_GPU_DEVICE_TYPES_H
#define MANO_INFERENCE_GPU_DEVICE_TYPES_H

#include <stdint.h>

/// Handle of a device buffer; 0 is the invalid sentinel.
typedef uint32_t mano_buffer_id_t;

/// Whether a buffer holds immutable weights or mutable activations.
typedef enum mano_buffer_kind {
    MANO_BUFFER_KIND_STORAGE = 0,
    MANO_BUFFER_KIND_WEIGHT = 1
} mano_buffer_kind_t;

/// Which model owns a device buffer; one device serves every model.
typedef enum mano_buffer_owner {
    MANO_BUFFER_OWNER_TRANSLATION = 0
} mano_buffer_owner_t;

/// The 64 byte std140 parameter block submitted with every dispatch. The
/// vector kernels read it as sixteen 32-bit cells, so the float and integer
/// members share one storage cell and never overlap.
typedef struct mano_param_block {
    uint32_t rows;
    uint32_t dim;
    uint32_t out;
    uint32_t aux0;
    uint32_t aux1;
    uint32_t aux2;
    uint32_t aux3;
    uint32_t aux4;
    uint32_t aux5;
    uint32_t flags;
    uint32_t aux6;
    uint32_t aux7;
    float eps;
    float scale;
    float f0;
    float f1;
} mano_param_block_t;

/// Binds one device buffer to one shader binding slot, from 1 to 7.
typedef struct mano_binding {
    uint32_t slot;
    mano_buffer_id_t buffer;
} mano_binding_t;

#endif // MANO_INFERENCE_GPU_DEVICE_TYPES_H
