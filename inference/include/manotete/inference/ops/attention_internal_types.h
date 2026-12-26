#ifndef MANOTETE_INFERENCE_OPS_ATTENTION_INTERNAL_TYPES_H
#define MANOTETE_INFERENCE_OPS_ATTENTION_INTERNAL_TYPES_H

#include <cstddef>
#include <span>

namespace manotete::inference::ops {
/// The three per-row planes one attention row reads.
struct attention_qkv_rows {
    const float *q;
    const float *k;
    const float *v;
};

struct attention_kv_view {
    std::size_t kv_row_stride;
    int kv_len;
    int head_dim;
};

struct attention_row_writes {
    float *out;
    float *scores;
};

struct attention_fa_writes {
    float *qs;
    float *out;
};

struct attention_query_shape {
    int n_q_head;
    int seq_q;
};

/// Cache geometry shared by the causal grouped query attention variants.
struct attention_kv_plan {
    int head_dim;
    float scale;
    int group;
    std::size_t head_stride;
    std::size_t kv_head_stride;
    int kv_base;
    std::span<const float> k;
    std::span<const float> v;
};
} // namespace manotete::inference::ops

#endif // MANOTETE_INFERENCE_OPS_ATTENTION_INTERNAL_TYPES_H
