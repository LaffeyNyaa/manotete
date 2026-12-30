#ifndef MANO_INFERENCE_TRANSLATE_MODEL_STATE_TYPES_H
#define MANO_INFERENCE_TRANSLATE_MODEL_STATE_TYPES_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/gpu/device_types.h"
#include "manotete/inference/model/weights_types.h"
#include "manotete/inference/ops/attention.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/translate/gpu_pipeline_types.h"

// `mano_model_view_t.caches` carries one borrowed pointer for the whole table,
// while the ops layer exposes one opaque handle per layer. Shared by the
// loader and the forward pass of one stateful model.
typedef struct mano_model_cache_table {
    mano_kv_cache_t **items;
    uint32_t count;
} mano_model_cache_table_t;

struct mano_model_state {
    uint32_t vocab_size;
    uint32_t n_embd;
    uint32_t n_layer;
    uint32_t n_head;
    uint32_t n_kv_head;
    uint32_t head_dim;
    uint32_t n_ff;
    uint32_t context_size;
    uint32_t batch_size;
    float rms_eps;
    float rope_freq_base;
    float sampling_top_p;
    float sampling_temp;
    int32_t sampling_top_k;
    mano_packed_weight_t *token_embd;
    mano_packed_weight_t *output;
    float *output_norm;
    size_t output_norm_count;
    mano_transformer_block_t *layers;
    mano_model_cache_table_t *cache_table;
    mano_arena_t *arena;
    unsigned char *arena_buffer;
    float *logits;
    size_t n_past;
    uint32_t *cached_tokens;
    size_t cached_token_count;
    mano_gpu_state_t gpu;
};

#endif // MANO_INFERENCE_TRANSLATE_MODEL_STATE_TYPES_H
