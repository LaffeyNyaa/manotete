#ifndef MANOTETE_INFERENCE_OPS_TENSOR_H
#define MANOTETE_INFERENCE_OPS_TENSOR_H

#include <cstddef>
#include <memory>
#include <span>

#include "manotete/inference/ops/tensor_types.h"

namespace manotete::inference::ops {
/// Bump allocator over a caller owned byte buffer. Allocations are 16 byte
/// aligned; a request that does not fit is logged and throws std::bad_alloc,
/// so no call site checks for a null result.
class arena {
  public:
    arena();
    explicit arena(std::span<std::byte> buffer);
    ~arena();

    arena(const arena &) = delete;
    arena &operator=(const arena &) = delete;
    arena(arena &&other) noexcept;
    arena &operator=(arena &&other) noexcept;

    void *alloc(std::size_t size);

    void reset();

    /// @param used Previously observed usage mark to restore.
    void rewind(std::size_t used);

    [[nodiscard]] std::size_t capacity() const;
    [[nodiscard]] std::size_t used() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/// @param src Source buffer; `dst` must not overlap it.
void copy(const float *src, int count, float *dst);

void fill(float *dst, const fill_request &request);

void add(const pair_inputs &inputs, int count, float *out);

void mul(const pair_inputs &inputs, int count, float *out);

void silu(const float *x, int count, float *out);

void sigmoid(const float *x, int count, float *out);

/// out = silu(gate) * up.
void swiglu(const swiglu_inputs &inputs, int count, float *out);

/// @param x In-place buffer whose first `count` elements are normalized.
void softmax(float *x, int count);

/// @param out Destination; must not alias `inputs.x`.
void rms_norm(const rms_norm_inputs &inputs, const norm_shape &shape,
              float *out);

/// @param out Destination; must not alias `inputs.x`.
void layer_norm(const layer_norm_inputs &inputs, const norm_shape &shape,
                float *out);

/// Regroups [seq, n_head * head_dim] into [n_head, seq, head_dim].
void split_heads(const float *src, const head_layout &layout, float *dst);

/// Regroups [n_head, seq, head_dim] into [seq, n_head * head_dim].
void merge_heads(const float *src, const head_layout &layout, float *dst);
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_TENSOR_H
