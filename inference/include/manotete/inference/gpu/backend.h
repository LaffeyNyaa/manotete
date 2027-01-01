#ifndef MANO_INFERENCE_GPU_BACKEND_H
#define MANO_INFERENCE_GPU_BACKEND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/backend_types.h"
#include "manotete/inference/gpu/device_types.h"
#include "manotete/inference/status.h"

/// One platform's compute backend. Exactly one table is defined per platform
/// build, and its functions operate on `state->platform`.
typedef struct {
    mano_status_t (*create)(mano_infer_backend_state_t *state);
    void (*destroy)(mano_infer_backend_state_t *state);

    mano_status_t (*buffer_create)(mano_infer_backend_state_t *state,
                                   mano_infer_buffer_t *record);

    void (*buffer_destroy)(mano_infer_backend_state_t *state,
                           mano_infer_buffer_t *record);

    mano_status_t (*buffer_upload)(mano_infer_backend_state_t *state,
                                   const mano_infer_buffer_t *record,
                                   const uint8_t *data, size_t size,
                                   size_t offset);

    mano_status_t (*buffer_download)(mano_infer_backend_state_t *state,
                                     const mano_infer_buffer_t *record,
                                     uint8_t *data, size_t size, size_t offset);

    mano_status_t (*kernel_compile)(mano_infer_backend_state_t *state,
                                    const void *code, size_t size,
                                    void **out_kernel);

    void (*kernel_destroy)(mano_infer_backend_state_t *state, void *kernel);

    mano_status_t (*kernel_binary_export)(mano_infer_backend_state_t *state,
                                          void *kernel, void **out_data,
                                          size_t *out_size,
                                          uint32_t *out_format);

    mano_status_t (*kernel_binary_import)(mano_infer_backend_state_t *state,
                                          uint32_t format, const void *data,
                                          size_t size, void **out_kernel);

    mano_status_t (*dispatch)(mano_infer_backend_state_t *state, void *kernel,
                              uint32_t gx, uint32_t gy, uint32_t gz,
                              const mano_param_block_t *params,
                              const mano_infer_binding_ref_t *bindings,
                              size_t binding_count);

    /// True when the device or context is gone and no further work can run.
    bool (*device_lost)(const mano_infer_backend_state_t *state);

    size_t (*adapter_total_bytes)(const mano_infer_backend_state_t *state);

    void (*fingerprint)(const mano_infer_backend_state_t *state,
                        uint64_t *out_hash);

    bool supports_slot_alias;
} mano_infer_backend_ops_t;

/// The backend compiled into this platform build.
extern const mano_infer_backend_ops_t mano_infer_backend_ops;

/// FNV-1a over the bytes, seeded so hashes chain. Shared by the backends
/// fingerprinting their adapter and by the device's cache fingerprint.
uint64_t mano_infer_gpu_hash(mano_infer_hash_input_t input);

#endif // MANO_INFERENCE_GPU_BACKEND_H
