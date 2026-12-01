#include "mano/inference/ops/attention.h"

#include <cmath>
#include <cstddef>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "mano/inference/ops/quant.h"

namespace mano::inference::ops {

namespace {

constexpr int fa_block = 64;
constexpr float fa_max_offset = 3.0f * 0.6931f;
constexpr float fa_init_max = -1.70141184e38f;

void attention_row(const float *q, const float *k, const float *v,
                   std::size_t kv_row_stride, int kv_len, int head_dim,
                   float scale, float *out, float *scores) {
    for (int p = 0; p < kv_len; ++p) {
        const float *krow = k + p * kv_row_stride;
        float a = 0.0f;

        for (int d = 0; d < head_dim; ++d) {
            a += q[d] * krow[d];
        }

        scores[p] = a * scale;
    }

    softmax(scores, kv_len);
    fill(out, 0.0f, head_dim);

    for (int p = 0; p < kv_len; ++p) {
        const float w = scores[p];
        const float *vrow = v + p * kv_row_stride;

        for (int d = 0; d < head_dim; ++d) {
            out[d] += w * vrow[d];
        }
    }
}

float fa_f16(float value) { return fp16_to_fp32(fp32_to_fp16(value)); }

void attention_row_fa(const float *q, const float *k, const float *v,
                      std::size_t kv_row_stride, int kv_len, int head_dim,
                      float scale, float *qs, float *out) {
    float m = fa_init_max;
    float l = 0.0f;
    float p[fa_block];

    for (int d = 0; d < head_dim; ++d) {
        qs[d] = fa_f16(q[d] * scale);
        out[d] = 0.0f;
    }

    for (int base = 0; base < kv_len; base += fa_block) {
        const int end = base + fa_block < kv_len ? base + fa_block : kv_len;
        const int count = end - base;
        float rowmax = fa_init_max;

        for (int c = 0; c < count; ++c) {
            const float *krow =
                k + static_cast<std::size_t>(base + c) * kv_row_stride;

            float a = 0.0f;

            for (int d = 0; d < head_dim; ++d) {
                a += qs[d] * fa_f16(krow[d]);
            }

            p[c] = a;

            if (a > rowmax) {
                rowmax = a;
            }
        }

        rowmax += fa_max_offset;
        const float mold = m;
        m = rowmax > mold ? rowmax : mold;
        const float em = std::exp(mold - m);
        l *= em;

        for (int d = 0; d < head_dim; ++d) {
            out[d] *= em;
        }

        for (int c = 0; c < count; ++c) {
            p[c] = fa_f16(std::exp(p[c] - m));
            l += p[c];
        }

        for (int c = 0; c < count; ++c) {
            const float *vrow =
                v + static_cast<std::size_t>(base + c) * kv_row_stride;

            const float w = p[c];

            for (int d = 0; d < head_dim; ++d) {
                out[d] += w * fa_f16(vrow[d]);
            }
        }
    }

    const float lrcp = l == 0.0f ? 0.0f : 1.0f / l;

    for (int d = 0; d < head_dim; ++d) {
        out[d] *= lrcp;
    }
}

} // namespace

struct kv_cache::impl {
    int n_kv_head = 0;
    int max_seq = 0;
    int head_dim = 0;
    int n_kv = 0;
    std::vector<float> k;
    std::vector<float> v;
};

kv_cache::kv_cache() : impl_(std::make_unique<impl>()) {}

kv_cache::kv_cache(int n_kv_head, int max_seq, int head_dim)
    : impl_(std::make_unique<impl>()) {
    if (init(n_kv_head, max_seq, head_dim) != 0) {
        throw std::invalid_argument("invalid kv cache shape");
    }
}

kv_cache::~kv_cache() = default;

kv_cache::kv_cache(kv_cache &&other) noexcept = default;
kv_cache &kv_cache::operator=(kv_cache &&other) noexcept = default;

int kv_cache::init(int n_kv_head, int max_seq, int head_dim) {
    if (n_kv_head <= 0 || max_seq <= 0 || head_dim <= 0) {
        return -1;
    }

    const std::size_t count = static_cast<std::size_t>(n_kv_head) *
                              static_cast<std::size_t>(max_seq) *
                              static_cast<std::size_t>(head_dim);

    impl_->n_kv_head = n_kv_head;
    impl_->max_seq = max_seq;
    impl_->head_dim = head_dim;
    impl_->n_kv = 0;
    impl_->k.resize(count);
    impl_->v.resize(count);
    return 0;
}

void kv_cache::destroy() {
    impl_->k.clear();
    impl_->k.shrink_to_fit();
    impl_->v.clear();
    impl_->v.shrink_to_fit();
    impl_->n_kv = 0;
}

int kv_cache::append(const float *k, const float *v, int seq) {
    impl &cache = *impl_;

    if (cache.k.empty() || k == nullptr || v == nullptr || seq <= 0 ||
        seq > cache.max_seq - cache.n_kv) {
        return -1;
    }

    const std::size_t head_dim = static_cast<std::size_t>(cache.head_dim);

    for (int h = 0; h < cache.n_kv_head; ++h) {
        for (int t = 0; t < seq; ++t) {
            std::memcpy(cache.k.data() +
                            (static_cast<std::size_t>(h) * cache.max_seq +
                             static_cast<std::size_t>(cache.n_kv + t)) *
                                head_dim,
                        k + (static_cast<std::size_t>(h) * seq + t) * head_dim,
                        head_dim * sizeof(float));

            std::memcpy(cache.v.data() +
                            (static_cast<std::size_t>(h) * cache.max_seq +
                             static_cast<std::size_t>(cache.n_kv + t)) *
                                head_dim,
                        v + (static_cast<std::size_t>(h) * seq + t) * head_dim,
                        head_dim * sizeof(float));
        }
    }

    cache.n_kv += seq;
    return 0;
}

void kv_cache::reset() { impl_->n_kv = 0; }

void kv_cache::set_n_kv(int n_kv) { impl_->n_kv = n_kv; }

int kv_cache::n_kv_head() const { return impl_->n_kv_head; }

int kv_cache::max_seq() const { return impl_->max_seq; }

int kv_cache::head_dim() const { return impl_->head_dim; }

int kv_cache::n_kv() const { return impl_->n_kv; }

float *kv_cache::k() { return impl_->k.data(); }

const float *kv_cache::k() const { return impl_->k.data(); }

float *kv_cache::v() { return impl_->v.data(); }

const float *kv_cache::v() const { return impl_->v.data(); }

int attention_kv(const kv_cache &cache, const float *q, int n_q_head, int seq_q,
                 float *out, arena &arena) {
    if (cache.k() == nullptr || q == nullptr || out == nullptr ||
        n_q_head <= 0 || seq_q <= 0 || cache.head_dim() <= 0 ||
        cache.n_kv_head() <= 0 || n_q_head % cache.n_kv_head() != 0 ||
        seq_q > cache.n_kv()) {
        return -1;
    }

    float *scores = static_cast<float *>(
        arena.alloc(static_cast<std::size_t>(cache.n_kv()) * sizeof(float)));

    const int head_dim = cache.head_dim();
    const float scale = 1.0f / std::sqrt(static_cast<float>(head_dim));
    const int group = n_q_head / cache.n_kv_head();
    const std::size_t head_stride = static_cast<std::size_t>(seq_q) * head_dim;

    const std::size_t kv_head_stride =
        static_cast<std::size_t>(cache.max_seq()) * head_dim;

    const int kv_base = cache.n_kv() - seq_q;

    const float *k_base = cache.k();
    const float *v_base = cache.v();

    for (int h = 0; h < n_q_head; ++h) {
        const int kv_h = h / group;

        const float *kh =
            k_base + static_cast<std::size_t>(kv_h) * kv_head_stride;

        const float *vh =
            v_base + static_cast<std::size_t>(kv_h) * kv_head_stride;

        for (int t = 0; t < seq_q; ++t) {
            attention_row(q + static_cast<std::size_t>(h) * head_stride +
                              static_cast<std::size_t>(t) * head_dim,
                          kh, vh, head_dim, kv_base + t + 1, head_dim, scale,
                          out + static_cast<std::size_t>(h) * head_stride +
                              static_cast<std::size_t>(t) * head_dim,
                          scores);
        }
    }

    return 0;
}

int attention_full(const float *q, const float *k, const float *v, int n_head,
                   int seq, int head_dim, float *out, arena &arena) {
    if (q == nullptr || k == nullptr || v == nullptr || out == nullptr ||
        n_head <= 0 || seq <= 0 || head_dim <= 0) {
        return -1;
    }

    float *scores = static_cast<float *>(
        arena.alloc(static_cast<std::size_t>(seq) * sizeof(float)));

    const float scale = 1.0f / std::sqrt(static_cast<float>(head_dim));
    const std::size_t head_stride = static_cast<std::size_t>(seq) * head_dim;

    for (int h = 0; h < n_head; ++h) {
        for (int t = 0; t < seq; ++t) {
            attention_row(q + static_cast<std::size_t>(h) * head_stride +
                              static_cast<std::size_t>(t) * head_dim,
                          k + static_cast<std::size_t>(h) * head_stride,
                          v + static_cast<std::size_t>(h) * head_stride,
                          head_dim, seq, head_dim, scale,
                          out + static_cast<std::size_t>(h) * head_stride +
                              static_cast<std::size_t>(t) * head_dim,
                          scores);
        }
    }

    return 0;
}

int attention_kv_fa(const kv_cache &cache, const float *q, int n_q_head,
                    int seq_q, float *out, arena &arena) {
    if (cache.k() == nullptr || q == nullptr || out == nullptr ||
        n_q_head <= 0 || seq_q <= 0 || cache.head_dim() <= 0 ||
        cache.n_kv_head() <= 0 || n_q_head % cache.n_kv_head() != 0 ||
        seq_q > cache.n_kv()) {
        return -1;
    }

    float *qs = static_cast<float *>(arena.alloc(
        static_cast<std::size_t>(cache.head_dim()) * sizeof(float)));

    const int head_dim = cache.head_dim();
    const float scale = 1.0f / std::sqrt(static_cast<float>(head_dim));
    const int group = n_q_head / cache.n_kv_head();
    const std::size_t head_stride = static_cast<std::size_t>(seq_q) * head_dim;

    const std::size_t kv_head_stride =
        static_cast<std::size_t>(cache.max_seq()) * head_dim;

    const int kv_base = cache.n_kv() - seq_q;

    const float *k_base = cache.k();
    const float *v_base = cache.v();

    for (int h = 0; h < n_q_head; ++h) {
        const int kv_h = h / group;

        const float *kh =
            k_base + static_cast<std::size_t>(kv_h) * kv_head_stride;

        const float *vh =
            v_base + static_cast<std::size_t>(kv_h) * kv_head_stride;

        for (int t = 0; t < seq_q; ++t) {
            attention_row_fa(q + static_cast<std::size_t>(h) * head_stride +
                                 static_cast<std::size_t>(t) * head_dim,
                             kh, vh, head_dim, kv_base + t + 1, head_dim, scale,
                             qs,
                             out + static_cast<std::size_t>(h) * head_stride +
                                 static_cast<std::size_t>(t) * head_dim);
        }
    }

    return 0;
}

} // namespace mano::inference::ops
