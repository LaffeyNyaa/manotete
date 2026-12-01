#pragma once

#include <cstddef>
#include <cstdint>

#include "mano/inference/ops/tensor.h"

namespace mano::inference::ops {

/** Scratch bytes one rope call draws from an arena. */
std::size_t rope_workspace_size(int head_dim);

/** Applies rotary position embedding in place to [n_head, seq, head_dim]. */
int rope_1d(float *x, const std::int32_t *positions, int n_head, int seq,
            int head_dim, float freq_base, arena &arena);

/**
 * Applies multimodal rotary position embedding in place. The head_dim / 2
 * rotation pairs are split into three sections using the temporal, height and
 * width position arrays.
 */
int rope_mrope(float *x, const std::int32_t *pos_t, const std::int32_t *pos_h,
               const std::int32_t *pos_w, const int sections[3], int n_head,
               int seq, int head_dim, float freq_base, arena &arena);

} // namespace mano::inference::ops
