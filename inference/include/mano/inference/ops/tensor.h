#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace mano::inference::ops {

/** Weight storage formats accepted by the linear and conv1d operators. */
enum class weight_type : int { F32 = 0, F16, Q4K, Q6K };

/**
 * Bump allocator over a caller owned byte buffer. Allocations are 16 byte
 * aligned; a request that does not fit is logged and throws std::bad_alloc.
 */
class arena {
  public:
    arena();
    arena(void *buffer, std::size_t capacity);
    ~arena();

    arena(const arena &) = delete;
    arena &operator=(const arena &) = delete;
    arena(arena &&other) noexcept;
    arena &operator=(arena &&other) noexcept;

    /** Reserves size bytes with 16 byte alignment. */
    void *alloc(std::size_t size);

    /** Empties the arena so its memory can be reused. */
    void reset();

    /** Restores a previously observed usage mark, freeing scratch blocks. */
    void rewind(std::size_t used);

    std::size_t capacity() const;
    std::size_t used() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/** Copies count floats from src into dst, which must not overlap src. */
void copy(const float *src, int count, float *dst);

void fill(float *dst, float value, int count);

void add(const float *a, const float *b, int count, float *out);

void mul(const float *a, const float *b, int count, float *out);

void scale(const float *x, float factor, int count, float *out);

/** Element wise silu into out, silu(x) = x / (1 + exp(-x)). */
void silu(const float *x, int count, float *out);

void sigmoid(const float *x, int count, float *out);

void tanh(const float *x, int count, float *out);

/** Gated linear unit into out, out = silu(gate) * up. */
void swiglu(const float *gate, const float *up, int count, float *out);

/** Numerically stable in place softmax over the first count elements of x. */
void softmax(float *x, int count);

/** RMS norm with weight over rows of dim elements. out must not alias x. */
void rms_norm(const float *x, const float *weight, int rows, int dim, float eps,
              float *out);

/**
 * Layer norm with weight and bias over rows of dim elements. weight or bias
 * may be null to skip the respective term. out must not alias x.
 */
void layer_norm(const float *x, const float *weight, const float *bias,
                int rows, int dim, float eps, float *out);

/** Gathers seq rows of hidden floats from an F32 embedding table. */
void embedding_gather(const float *table, int hidden,
                      const std::int32_t *tokens, int seq, float *out);

/** Regroups [seq, n_head * head_dim] into [n_head, seq, head_dim]. */
void split_heads(const float *src, int seq, int n_head, int head_dim,
                 float *dst);

/** Regroups [n_head, seq, head_dim] into [seq, n_head * head_dim]. */
void merge_heads(const float *src, int seq, int n_head, int head_dim,
                 float *dst);

} // namespace mano::inference::ops
