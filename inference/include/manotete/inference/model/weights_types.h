#ifndef MANOTETE_INFERENCE_MODEL_WEIGHTS_TYPES_H
#define MANOTETE_INFERENCE_MODEL_WEIGHTS_TYPES_H

#include <vector>

#include "manotete/inference/ops/weights.h"

namespace manotete::inference::model {
/// One transformer block of a language model.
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
} // namespace manotete::inference::model

#endif // MANOTETE_INFERENCE_MODEL_WEIGHTS_TYPES_H
