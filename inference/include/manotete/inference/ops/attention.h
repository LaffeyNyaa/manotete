#ifndef MANOTETE_INFERENCE_OPS_ATTENTION_H
#define MANOTETE_INFERENCE_OPS_ATTENTION_H

#include <memory>

#include "manotete/inference/ops/tensor.h"

namespace manotete::inference::ops {
/// Buffers are laid out as [n_kv_head, max_seq, head_dim] and owned by the
/// cache.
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

    /// Appends [n_kv_head, seq, head_dim] rows and advances the cache position.
    /// @param seq Current sequence position.
    /// @return Cache position after appending.
    int append(const float *k, const float *v, int seq);

    void reset();
    void set_n_kv(int n_kv);

    [[nodiscard]] int n_kv_head() const;
    [[nodiscard]] int max_seq() const;
    [[nodiscard]] int head_dim() const;
    [[nodiscard]] int n_kv() const;
    float *k();
    [[nodiscard]] const float *k() const;
    float *v();
    [[nodiscard]] const float *v() const;

    /// @param q Query rows laid out as [n_q_head, seq_q, head_dim].
    int attention_kv(const float *q, int n_q_head, int seq_q, float *out,
                     arena &arena) const;

    /// Reproduces the llama.cpp flash attention path.
    int attention_kv_fa(const float *q, int n_q_head, int seq_q, float *out,
                        arena &arena) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_ATTENTION_H
