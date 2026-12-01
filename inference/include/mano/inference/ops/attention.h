#pragma once

#include <memory>

#include "mano/inference/ops/tensor.h"

namespace mano::inference::ops {

/**
 * Per layer key value cache. Buffers are laid out as
 * [n_kv_head, max_seq, head_dim] and owned by the cache.
 */
class kv_cache {
  public:
    kv_cache();
    kv_cache(int n_kv_head, int max_seq, int head_dim);
    ~kv_cache();

    kv_cache(const kv_cache &) = delete;
    kv_cache &operator=(const kv_cache &) = delete;
    kv_cache(kv_cache &&other) noexcept;
    kv_cache &operator=(kv_cache &&other) noexcept;

    int init(int n_kv_head, int max_seq, int head_dim);

    void destroy();

    /**
     * Appends seq tokens of [n_kv_head, seq, head_dim] rows and advances the
     * cache position.
     */
    int append(const float *k, const float *v, int seq);

    void reset();
    void set_n_kv(int n_kv);

    int n_kv_head() const;
    int max_seq() const;
    int head_dim() const;
    int n_kv() const;
    float *k();
    const float *k() const;
    float *v();
    const float *v() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

/** Causal grouped query attention over the cache. */
int attention_kv(const kv_cache &cache, const float *q, int n_q_head, int seq_q,
                 float *out, arena &arena);

/** Same as attention_kv, reproducing the llama.cpp flash attention path. */
int attention_kv_fa(const kv_cache &cache, const float *q, int n_q_head,
                    int seq_q, float *out, arena &arena);

/** Bidirectional attention without causal mask. */
int attention_full(const float *q, const float *k, const float *v, int n_head,
                   int seq, int head_dim, float *out, arena &arena);

} // namespace mano::inference::ops
