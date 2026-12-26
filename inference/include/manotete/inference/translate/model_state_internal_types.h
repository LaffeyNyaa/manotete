#ifndef MANOTETE_INFERENCE_SRC_TRANSLATE_MODEL_STATE_INTERNAL_TYPES_H
#define MANOTETE_INFERENCE_SRC_TRANSLATE_MODEL_STATE_INTERNAL_TYPES_H

#include <array>
#include <cstdint>
#include <string_view>

#include "manotete/inference/ops/weights.h"
#include "manotete/inference/translate/model_state.h"

namespace manotete::inference::translate {
/// One block tensor the loader fills, paired with the filename suffix that
/// names it so a tensor can never be loaded into another's slot.
struct weight_entry {
    std::string_view suffix;
    ops::packed_weight *weight;
};

/// Rows a forward pass needs, all carved from the model arena at once.
struct forward_scratch {
    float *x;
    float *normed;
    float *q_raw;
    float *q;
    float *qn;
    float *k_raw;
    float *k;
    float *kn;
    float *v_raw;
    float *v;
    float *attended;
    float *merged;
    float *gate;
    float *up;
    float *hidden;
    float *delta;
};

/// Block inputs that stay the same while every layer runs.
struct block_inputs {
    const forward_scratch *scratch;
    const std::array<std::int32_t, batch_tokens> *positions;
    std::uint32_t rows;
    std::uint32_t kv_dim;
    pass_state *pass;
};
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_SRC_TRANSLATE_MODEL_STATE_INTERNAL_TYPES_H
