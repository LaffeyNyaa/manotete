#ifndef MANO_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_H
#define MANO_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/device_types.h"
#include "manotete/inference/status.h"
#include "manotete/inference/translate/gpu_kernel_shapes.h"
#include "manotete/inference/translate/gpu_layer_executor_types.h"
#include "manotete/inference/translate/gpu_pipeline_types.h"

/// Runs the GPU kernels of one forward pass against the carried pass state.
typedef struct mano_gpu_layer_executor mano_gpu_layer_executor_t;

/// @param device Device the kernels dispatch onto; must outlive the executor.
/// @param model Model dimensions and weights of the pass.
/// @param pass Carried pass state the executor reads and updates.
/// @return NULL when the executor cannot be allocated.
mano_gpu_layer_executor_t *
mano_gpu_layer_executor_create(mano_device_t *device,
                               const mano_model_view_t *model,
                               mano_pass_state_t *pass);

/// Releases the executor; borrowed device, model and pass stay alive.
void mano_gpu_layer_executor_destroy(mano_gpu_layer_executor_t *executor);

/// Embeds the input tokens and positions and uploads the carried state.
mano_status_t mano_gpu_layer_executor_prepare_input(
    mano_gpu_layer_executor_t *executor, mano_buffer_id_t token_embd,
    uint32_t rows, const uint32_t *tokens, size_t n_past);

/// Uploads the host carried state when the pass is not already on the GPU.
mano_status_t
mano_gpu_layer_executor_upload_carried(mano_gpu_layer_executor_t *executor,
                                       uint32_t rows, float *x);

/// Normalises the last row, projects it to logits and downloads them.
mano_status_t
mano_gpu_layer_executor_output_stage(mano_gpu_layer_executor_t *executor,
                                     const mano_output_buffers_t *buffers,
                                     uint32_t rows, float *x);

/// @return The normalised query, key and rotated value buffers.
mano_attention_projection_t
mano_gpu_layer_executor_attention_project(mano_gpu_layer_executor_t *executor,
                                          const mano_layer_state_t *gpu_layer,
                                          uint32_t rows);

/// @return OK, or ERR_RANGE when the scores exceed the compute budget.
mano_status_t mano_gpu_layer_executor_attention_mix(
    mano_gpu_layer_executor_t *executor, const mano_layer_state_t *gpu_layer,
    const mano_mix_launch_t *location,
    const mano_attention_projection_t *projected);

/// Runs the feed-forward stage of one decoder block.
mano_status_t
mano_gpu_layer_executor_ffn_stage(mano_gpu_layer_executor_t *executor,
                                  const mano_layer_state_t *gpu_layer,
                                  uint32_t rows);

#endif // MANO_INFERENCE_TRANSLATE_GPU_LAYER_EXECUTOR_H
