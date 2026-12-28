#ifndef MANOTETE_INFERENCE_OPS_TENSOR_VIEW_H
#define MANOTETE_INFERENCE_OPS_TENSOR_VIEW_H

#include <memory>

#include "manotete/inference/ops/tensor_types.h"

namespace manotete::inference::ops {
/// Mutable float destination view for elementwise and normalization kernels;
/// the view borrows a caller owned buffer and never allocates one.
class tensor_view {
  public:
    tensor_view(float *data, int count);
    ~tensor_view();

    tensor_view(const tensor_view &) = delete;
    tensor_view &operator=(const tensor_view &) = delete;
    tensor_view(tensor_view &&other) noexcept;
    tensor_view &operator=(tensor_view &&other) noexcept;

    [[nodiscard]] float *data() const;
    [[nodiscard]] int count() const;

    /// @param src Source buffer; must not overlap the view.
    void copy(const float *src, int count);

    void fill(const fill_request &request);

    void add(const pair_inputs &inputs, int count);

    void mul(const pair_inputs &inputs, int count);

    void silu(const float *x, int count);

    void sigmoid(const float *x, int count);

    /// out = silu(gate) * up.
    void swiglu(const swiglu_inputs &inputs, int count);

    /// In-place normalization over the first `count` elements of the view.
    void softmax(int count);

    /// @param shape Row and column extents; must not alias `inputs.x`.
    void rms_norm(const rms_norm_inputs &inputs, const norm_shape &shape);

    /// @param shape Row and column extents; must not alias `inputs.x`.
    void layer_norm(const layer_norm_inputs &inputs, const norm_shape &shape);

    /// Regroups [seq, n_head * head_dim] into [n_head, seq, head_dim].
    void split_heads(const float *src, const head_layout &layout);

    /// Regroups [n_head, seq, head_dim] into [seq, n_head * head_dim].
    void merge_heads(const float *src, const head_layout &layout);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_TENSOR_VIEW_H
