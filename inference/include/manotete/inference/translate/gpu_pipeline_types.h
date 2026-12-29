#ifndef MANO_INFERENCE_TRANSLATE_GPU_PIPELINE_TYPES_H
#define MANO_INFERENCE_TRANSLATE_GPU_PIPELINE_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/gpu/device_types.h"
#include "manotete/inference/model/weights_types.h"
#include "manotete/inference/ops/attention.h"
#include "manotete/inference/ops/tensor_types.h"
#include "manotete/inference/ops/weights.h"

/// Device buffers and weight formats of one resident transformer layer.
typedef struct mano_layer_state {
    mano_buffer_id_t attn_norm;
    mano_buffer_id_t attn_q;
    mano_buffer_id_t attn_k;
    mano_buffer_id_t attn_v;
    mano_buffer_id_t attn_output;
    mano_buffer_id_t attn_q_norm;
    mano_buffer_id_t attn_k_norm;
    mano_buffer_id_t ffn_norm;
    mano_buffer_id_t ffn_gate;
    mano_buffer_id_t ffn_up;
    mano_buffer_id_t ffn_down;
    mano_buffer_id_t cache;
    mano_buffer_id_t v_cache;
    mano_weight_type_t attn_q_type;
    mano_weight_type_t attn_k_type;
    mano_weight_type_t attn_v_type;
    mano_weight_type_t attn_output_type;
    mano_weight_type_t ffn_gate_type;
    mano_weight_type_t ffn_up_type;
    mano_weight_type_t ffn_down_type;
} mano_layer_state_t;

/// Device residency of one translation model; the device must outlive it.
typedef struct mano_gpu_state {
    mano_device_t *device;
    mano_layer_state_t *layers;
    uint32_t layer_count;
    uint32_t layer_capacity;
    mano_buffer_id_t token_embd;
    mano_buffer_id_t output;
    mano_buffer_id_t output_norm;
} mano_gpu_state_t;

/// Borrowed dimensions and weights of the loaded translation model.
typedef struct mano_model_view {
    uint32_t n_embd;
    uint32_t n_layer;
    uint32_t n_head;
    uint32_t n_kv_head;
    uint32_t head_dim;
    uint32_t n_ff;
    uint32_t context_size;
    uint32_t vocab_size;
    float rms_eps;
    float rope_freq_base;
    const mano_packed_weight_t *token_embd;
    const mano_packed_weight_t *output;
    const float *output_norm;
    const mano_transformer_block_t *layers;
    mano_kv_cache_t *caches;
    float *logits;
} mano_model_view_t;

/// Carried buffers of a single forward pass.
typedef struct mano_pass_state {
    bool x_on_gpu;
    uint32_t x_current;
    mano_buffer_id_t positions;
    mano_buffer_id_t scores;
    mano_buffer_id_t x[2];
} mano_pass_state_t;

#endif // MANO_INFERENCE_TRANSLATE_GPU_PIPELINE_TYPES_H
