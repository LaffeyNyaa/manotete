#ifndef MANOTETE_INFERENCE_OPS_TENSOR_H
#define MANOTETE_INFERENCE_OPS_TENSOR_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace manotete::inference::ops {
enum class weight_type : std::uint8_t { F32 = 0, F16, Q4K, Q6K };

/**
 * Bump allocator over a caller owned byte buffer. Allocations are 16 byte
 * aligned; a request that does not fit is logged and throws std::bad_alloc,
 * so no call site checks for a null result.
 */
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

    /** Restores a previously observed usage mark, freeing scratch blocks. */
    void rewind(std::size_t used);

    [[nodiscard]] std::size_t capacity() const;
    [[nodiscard]] std::size_t used() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/** dst must not overlap src. */
void copy(const float *src, int count, float *dst);

/** Packed so a fill's value and count can never be swapped at a call. */
struct fill_request {
    float value;
    int count;
};

void fill(float *dst, const fill_request &request);

/** Bundled so add and mul can never exchange their two inputs at a call. */
struct pair_inputs {
    const float *a;
    const float *b;
};

void add(const pair_inputs &inputs, int count, float *out);

void mul(const pair_inputs &inputs, int count, float *out);

void silu(const float *x, int count, float *out);

void sigmoid(const float *x, int count, float *out);

/** Packed so a swiglu call can never exchange the gate row with the up row. */
struct swiglu_inputs {
    const float *gate;
    const float *up;
};

/** out = silu(gate) * up. */
void swiglu(const swiglu_inputs &inputs, int count, float *out);

/** Numerically stable in place softmax over the first count elements of x. */
void softmax(float *x, int count);

/** Bundled so a norm cannot mix extents with epsilon; both norms share it. */
struct norm_shape {
    int rows;
    int dim;
    float eps;
};

/** Bundled so x and weight can never be exchanged at a call. */
struct rms_norm_inputs {
    const float *x;
    const float *weight;
};

/** out must not alias inputs.x; inputs.weight holds shape.dim elements. */
void rms_norm(const rms_norm_inputs &inputs, const norm_shape &shape,
              float *out);

/** Bundled so x, weight and bias can never be exchanged at a call. */
struct layer_norm_inputs {
    const float *x;
    const float *weight;
    const float *bias;
};

/** Null weight or bias skips that term; out must not alias inputs.x. */
void layer_norm(const layer_norm_inputs &inputs, const norm_shape &shape,
                float *out);

/** Bundled so extents cannot be traded; split and merge share one layout. */
struct head_layout {
    int seq;
    int n_head;
    int head_dim;
};

/** Regroups [seq, n_head * head_dim] into [n_head, seq, head_dim]. */
void split_heads(const float *src, const head_layout &layout, float *dst);

/** Regroups [n_head, seq, head_dim] into [seq, n_head * head_dim]. */
void merge_heads(const float *src, const head_layout &layout, float *dst);
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_TENSOR_H
