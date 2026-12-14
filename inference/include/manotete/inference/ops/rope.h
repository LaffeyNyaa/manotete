#ifndef MANOTETE_INFERENCE_OPS_ROPE_H
#define MANOTETE_INFERENCE_OPS_ROPE_H

#include <cstddef>
#include <cstdint>

#include "manotete/inference/ops/tensor.h"

namespace manotete::inference::ops {
std::size_t rope_workspace_size(int head_dim);

/** Applies rotary position embedding in place to [n_head, seq, head_dim]. */
int rope_1d(float *x, const std::int32_t *positions, int n_head, int seq,
            int head_dim, float freq_base, arena &arena);
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_ROPE_H
