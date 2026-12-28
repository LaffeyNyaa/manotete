#ifndef MANOTETE_INFERENCE_OPS_ROPE_H
#define MANOTETE_INFERENCE_OPS_ROPE_H

#include <cstddef>
#include <cstdint>
#include <span>

#include "manotete/inference/ops/tensor.h"

namespace manotete::inference::ops {
std::size_t rope_workspace_size(int head_dim);

/// Rotary position embedding kernels over an arena-provided scratch buffer.
class rope_kernel {
  public:
    /// @param x In-place tensor laid out as [n_head, seq, head_dim].
    static int rope_1d(float *x, const std::int32_t *positions, int n_head,
                       int seq, int head_dim, float freq_base, arena &arena);

  private:
    struct rope_shape {
        int n_head;
        int seq;
        int head_dim;
    };

    static int rope_apply(float *x, std::span<const std::int32_t *const> pos,
                          std::span<const int> sections,
                          const rope_shape &shape, float freq_base,
                          arena &arena);
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_ROPE_H
