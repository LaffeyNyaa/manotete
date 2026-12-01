#pragma once

#include "mano/inference/model/gguf.h"
#include "mano/inference/ops/weights.h"

namespace mano::inference::model {

/** One transformer block of a language model. */
struct transformer_block {
    ops::packed_weight attn_norm;
    ops::packed_weight attn_q;
    ops::packed_weight attn_k;
    ops::packed_weight attn_v;
    ops::packed_weight attn_output;
    float *attn_q_norm;
    float *attn_k_norm;
    ops::packed_weight ffn_norm;
    ops::packed_weight ffn_gate;
    ops::packed_weight ffn_up;
    ops::packed_weight ffn_down;
};

/** Loads one tensor from the archive into out in its stored form. */
void weight_load(gguf &ctx, const char *name, ops::packed_weight &out);

/** Releases the buffer of one packed weight. */
void weight_destroy(ops::packed_weight &weight);

/** Loads one tensor from the archive as single precision floats. */
float *float_load(gguf &ctx, const char *name);

} // namespace mano::inference::model
