#ifndef MANO_INFERENCE_TRANSLATE_GPU_PIPELINE_STATE_H
#define MANO_INFERENCE_TRANSLATE_GPU_PIPELINE_STATE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/device_types.h"
#include "manotete/inference/status.h"
#include "manotete/inference/translate/gpu_kernel_shapes.h"
#include "manotete/inference/translate/gpu_pipeline_types.h"

/// Owns the GPU residency and stage transitions of one translation pass.
typedef struct mano_gpu_pipeline_state mano_gpu_pipeline_state_t;

/// @param state Device residency buffers, which must outlive the pipeline.
/// @param model Model dimensions and weights of the pass.
/// @return NULL when the pipeline cannot be allocated.
mano_gpu_pipeline_state_t *
mano_gpu_pipeline_state_create(mano_gpu_state_t *state,
                               const mano_model_view_t *model);

void mano_gpu_pipeline_state_destroy(mano_gpu_pipeline_state_t *pipeline);

/// @return Device bytes the weights and caches outside the layers require.
size_t mano_gpu_pipeline_state_fixed_bytes(const mano_model_view_t *model);

/// @param budget_bytes Maximum weight budget.
/// @param out_bytes Optional receiver for the weight bytes of the planned
/// layers.
/// @return How many layers fit `budget_bytes`.
size_t mano_gpu_pipeline_state_plan_layers(const mano_model_view_t *model,
                                           size_t budget_bytes,
                                           size_t *out_bytes);

/// Releases every device buffer owned by the model.
void mano_gpu_pipeline_state_detach(mano_gpu_state_t *state);

/// @param requested_layers Upper bound on resident layers.
/// @param out_layers Receiver for the count of layers that became resident.
/// @return OK, ERR_CANCELLED when cancellation is requested, or ERR_UNSUPPORTED
/// on an unsupported norm format.
mano_status_t
mano_gpu_pipeline_state_attach(mano_gpu_pipeline_state_t *pipeline,
                               uint32_t requested_layers, uint32_t *out_layers);

mano_gpu_stage_t
mano_gpu_pipeline_state_begin(mano_gpu_pipeline_state_t *pipeline,
                              uint32_t rows, const uint32_t *tokens,
                              size_t n_past, mano_pass_state_t *pass);

/// Downloads the carried state when it lives on the device.
mano_gpu_stage_t
mano_gpu_pipeline_state_sync_host(mano_gpu_pipeline_state_t *pipeline,
                                  uint32_t rows, float *x,
                                  mano_pass_state_t *pass);

/// Runs one resident decoder block on the device.
mano_gpu_stage_t
mano_gpu_pipeline_state_layer(mano_gpu_pipeline_state_t *pipeline,
                              uint32_t index, uint32_t rows, float *x,
                              mano_pass_state_t *pass);

/// @return OK with logits ready, FALLBACK when the host must run the output
/// layer, or ERROR.
mano_gpu_stage_t
mano_gpu_pipeline_state_end(mano_gpu_pipeline_state_t *pipeline, uint32_t rows,
                            float *x, mano_pass_state_t *pass);

#endif // MANO_INFERENCE_TRANSLATE_GPU_PIPELINE_STATE_H
