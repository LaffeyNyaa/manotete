#pragma once

#include <vector>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/ops/weights.h"

namespace manotete::inference::model {
/** One transformer block of a language model. */
struct transformer_block {
    ops::packed_weight attn_norm;
    ops::packed_weight attn_q;
    ops::packed_weight attn_k;
    ops::packed_weight attn_v;
    ops::packed_weight attn_output;
    std::vector<float> attn_q_norm;
    std::vector<float> attn_k_norm;
    ops::packed_weight ffn_norm;
    ops::packed_weight ffn_gate;
    ops::packed_weight ffn_up;
    ops::packed_weight ffn_down;
};

/** Loads one tensor in its stored form; on failure out.data stays null so the
    caller can destroy the weight safely. */
void weight_load(gguf &ctx, const char *name, ops::packed_weight &out);

void weight_destroy(ops::packed_weight &weight);

/** Loads one tensor as single precision floats; the caller owns the result. */
std::vector<float> float_load(gguf &ctx, const char *name);
} // namespace manotete::inference::model
