#ifndef MANO_INFERENCE_MODEL_WEIGHTS_TYPES_H
#define MANO_INFERENCE_MODEL_WEIGHTS_TYPES_H

#include <stddef.h>

#include "manotete/inference/ops/weights.h"

/// One transformer block of a language model; the packed weights stay in their
/// stored form and the two per-head norms are already single precision. The
/// owner of the block owns every pointer inside it, so a block copied by value
/// would alias them.
typedef struct mano_transformer_block {
    mano_packed_weight_t *attn_norm;
    mano_packed_weight_t *attn_q;
    mano_packed_weight_t *attn_k;
    mano_packed_weight_t *attn_v;
    mano_packed_weight_t *attn_output;
    float *attn_q_norm;
    size_t attn_q_norm_count;
    float *attn_k_norm;
    size_t attn_k_norm_count;
    mano_packed_weight_t *ffn_norm;
    mano_packed_weight_t *ffn_gate;
    mano_packed_weight_t *ffn_up;
    mano_packed_weight_t *ffn_down;
} mano_transformer_block_t;

#endif // MANO_INFERENCE_MODEL_WEIGHTS_TYPES_H
