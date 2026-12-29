#ifndef MANO_INFERENCE_TRANSLATE_MODEL_STATE_H
#define MANO_INFERENCE_TRANSLATE_MODEL_STATE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/device_types.h"
#include "manotete/inference/ops/sampler_types.h"
#include "manotete/inference/status.h"
#include "manotete/inference/translate/gpu_pipeline_types.h"

/// Context and batch limits of the translation model.
#define MANO_TRANSLATE_CONTEXT_TOKENS 1024U
#define MANO_TRANSLATE_BATCH_TOKENS 256U

/// State one loaded translation model owns.
typedef struct mano_model_state mano_model_state_t;

/// @return NULL when the model cannot be allocated.
mano_model_state_t *mano_model_state_create(void);

void mano_model_state_destroy(mano_model_state_t *state);

/// Releases all weights, caches and device buffers owned by the model.
void mano_model_state_release(mano_model_state_t *state);

/// @param path NUL-terminated GGUF file path.
/// @return OK, ERR_CANCELLED when cancellation is requested, or a load error.
mano_status_t mano_model_state_load(mano_model_state_t *state,
                                    const char *path);

/// @return A borrowed view of the model's dimensions and weights.
mano_model_view_t mano_model_state_device_view(mano_model_state_t *state);

/// @return Sampling parameters derived from the model's metadata.
mano_sampler_params_t
mano_model_state_default_params(const mano_model_state_t *state);

/// Runs `seq` tokens from `tokens` through the model.
mano_status_t mano_model_state_forward(mano_model_state_t *state,
                                       const uint32_t *tokens, size_t seq);

/// Teacher forces a prompt after the longest KV prefix shared with the previous
/// prompt, so a repeated instruction block is not run again.
mano_status_t mano_model_state_prefill_prompt(mano_model_state_t *state,
                                              const uint32_t *tokens,
                                              size_t token_count);

uint32_t mano_model_state_vocab_size(const mano_model_state_t *state);
uint32_t mano_model_state_context_size(const mano_model_state_t *state);
const float *mano_model_state_logits(const mano_model_state_t *state);
mano_gpu_state_t *mano_model_state_gpu(mano_model_state_t *state);

const mano_gpu_state_t *
mano_model_state_gpu_const(const mano_model_state_t *state);

/// @param requested_layers Upper bound on resident layers.
/// @param out_layers Receiver for the count that became resident.
/// @return OK, ERR_CANCELLED, or a device error.
mano_status_t mano_model_state_attach_gpu(mano_model_state_t *state,
                                          uint32_t requested_layers,
                                          uint32_t *out_layers);

void mano_model_state_detach_gpu(mano_model_state_t *state);
size_t mano_model_state_gpu_fixed_bytes(const mano_model_state_t *state);

/// @param out_bytes Optional receiver for the weight bytes of the planned
/// layers.
/// @return How many layers fit `budget_bytes`.
size_t mano_model_state_gpu_plan_layers(const mano_model_state_t *state,
                                        size_t budget_bytes, size_t *out_bytes);

#endif // MANO_INFERENCE_TRANSLATE_MODEL_STATE_H
