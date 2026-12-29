#ifndef MANO_INFERENCE_GPU_GL_BACKEND_H
#define MANO_INFERENCE_GPU_GL_BACKEND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/backend_types.h"
#include "manotete/inference/gpu/device_types.h"

/// State of the OpenGL backend, owned by `backend_state::platform`.
typedef struct mano_infer_gl_backend mano_infer_gl_backend_t;

bool mano_infer_gl_backend_create(mano_infer_backend_state_t *state);

void mano_infer_gl_backend_destroy(mano_infer_backend_state_t *state);

bool mano_infer_gl_backend_buffer_create(mano_infer_backend_state_t *state,
                                         mano_infer_buffer_t *record);

void mano_infer_gl_backend_buffer_destroy(mano_infer_backend_state_t *state,
                                          mano_infer_buffer_t *record);

bool mano_infer_gl_backend_buffer_upload(mano_infer_backend_state_t *state,
                                         const mano_infer_buffer_t *record,
                                         const uint8_t *data, size_t size,
                                         size_t offset);

bool mano_infer_gl_backend_buffer_download(mano_infer_backend_state_t *state,
                                           const mano_infer_buffer_t *record,
                                           uint8_t *data, size_t size,
                                           size_t offset);

bool mano_infer_gl_backend_kernel_compile(mano_infer_backend_state_t *state,
                                          const void *code, size_t size,
                                          void **out_kernel);

void mano_infer_gl_backend_kernel_destroy(mano_infer_backend_state_t *state,
                                          void *kernel);

bool mano_infer_gl_backend_kernel_binary_export(
    mano_infer_backend_state_t *state, void *kernel, void **out_data,
    size_t *out_size, uint32_t *out_format);

bool mano_infer_gl_backend_kernel_binary_import(
    mano_infer_backend_state_t *state, uint32_t format, const void *data,
    size_t size, void **out_kernel);

bool mano_infer_gl_backend_dispatch(mano_infer_backend_state_t *state,
                                    void *kernel, uint32_t gx, uint32_t gy,
                                    uint32_t gz,
                                    const mano_param_block_t *params,
                                    const mano_infer_binding_ref_t *bindings,
                                    size_t binding_count);

bool mano_infer_gl_backend_device_lost(const mano_infer_backend_state_t *state);

size_t mano_infer_gl_backend_adapter_total_bytes(
    const mano_infer_backend_state_t *state);

void mano_infer_gl_backend_fingerprint(const mano_infer_backend_state_t *state,
                                       uint64_t *out_hash);

#endif // MANO_INFERENCE_GPU_GL_BACKEND_H
