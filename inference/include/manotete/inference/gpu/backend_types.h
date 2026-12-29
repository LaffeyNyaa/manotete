#ifndef MANO_INFERENCE_GPU_BACKEND_TYPES_H
#define MANO_INFERENCE_GPU_BACKEND_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/shader.h"

/// One device buffer as tracked by the device and the platform backend.
typedef struct mano_infer_buffer {
    uint32_t id;
    size_t bytes;
    bool weight;
    bool arena;
    bool leased;
    bool alive;
    uint32_t owner;
    void *backend;
} mano_infer_buffer_t;

/// One compiled compute kernel, either imported from the cache or compiled.
typedef struct mano_infer_kernel {
    const mano_gpu_shader_t *shader;
    void *backend;
    bool from_cache;
} mano_infer_kernel_t;

/// A buffer bound to one shader slot during a dispatch.
typedef struct mano_infer_binding_ref {
    uint32_t slot;
    mano_infer_buffer_t *buffer;
} mano_infer_binding_ref_t;

/// State shared by the public device wrapper and the platform backend.
typedef struct mano_infer_backend_state {
    void *platform;
} mano_infer_backend_state_t;

/// Bytes and seed for one FNV-1a pass, kept together so a swapped size and
/// seed cannot compile.
typedef struct mano_infer_hash_input {
    const void *data;
    size_t size;
    uint64_t seed;
} mano_infer_hash_input_t;

#endif // MANO_INFERENCE_GPU_BACKEND_TYPES_H
