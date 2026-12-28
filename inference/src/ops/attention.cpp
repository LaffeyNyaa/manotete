#include "manotete/inference/ops/attention.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <ranges>
#include <span>
#include <stdexcept>
#include <vector>

#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_view.h"

namespace manotete::inference::ops {
namespace {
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

constexpr int fa_block = 64;
constexpr float fa_max_offset = 3.0F * std::numbers::ln2_v<float>;
constexpr float fa_init_max = -1.70141184e38F;

float fa_f16(float value) { return fp16_to_fp32(fp32_to_fp16(value)); }

std::size_t kv_cache_elements(const kv_cache &cache) {
    return static_cast<std::size_t>(cache.n_kv_head()) *
           static_cast<std::size_t>(cache.max_seq()) *
           static_cast<std::size_t>(cache.head_dim());
}

class attention_kv_plan {
  public:
    explicit attention_kv_plan(const kv_cache &cache,
                               const attention_query_shape &shape)
        : head_dim(cache.head_dim()),
          scale(1.0F / std::sqrt(static_cast<float>(cache.head_dim()))),
          group(shape.n_q_head / cache.n_kv_head()),
          head_stride(static_cast<std::size_t>(shape.seq_q) *
                      static_cast<std::size_t>(cache.head_dim())),
          kv_head_stride(static_cast<std::size_t>(cache.max_seq()) *
                         static_cast<std::size_t>(cache.head_dim())),
          kv_base(cache.n_kv() - shape.seq_q),
          k(cache.k(), kv_cache_elements(cache)),
          v(cache.v(), kv_cache_elements(cache)) {}

    int head_dim;
    float scale;
    int group;
    std::size_t head_stride;
    std::size_t kv_head_stride;
    int kv_base;
    std::span<const float> k;
    std::span<const float> v;
};

bool attention_kv_shape_valid(const kv_cache &cache, const float *q,
                              const float *out, int n_q_head, int seq_q) {
    return cache.k() != nullptr && q != nullptr && out != nullptr &&
           n_q_head > 0 && seq_q > 0 && cache.head_dim() > 0 &&
           cache.n_kv_head() > 0 && n_q_head % cache.n_kv_head() == 0 &&
           seq_q <= cache.n_kv();
}

class attention_kv_executor {
  public:
    static void run(const attention_kv_plan &plan,
                    const attention_query_shape &shape, const float *q,
                    float *out, bool flash, float *scratch) {
        if (!flash) {
            attention_kv_rows(
                q, shape, out, plan,
                [&plan, scratch](const float *q_row, const float *k_head,
                                 const float *v_head, int kv_len,
                                 float *out_row) {
                    attention_row(
                        attention_qkv_rows{
                            .q = q_row,
                            .k = k_head,
                            .v = v_head,
                        },
                        attention_kv_view{
                            .kv_row_stride =
                                static_cast<std::size_t>(plan.head_dim),
                            .kv_len = kv_len,
                            .head_dim = plan.head_dim,
                        },
                        plan.scale,
                        attention_row_writes{
                            .out = out_row,
                            .scores = scratch,
                        });
                });

            return;
        }

        attention_kv_rows(
            q, shape, out, plan,
            [&plan, scratch](const float *q_row, const float *k_head,
                             const float *v_head, int kv_len, float *out_row) {
                attention_row_fa(
                    attention_qkv_rows{.q = q_row, .k = k_head, .v = v_head},
                    attention_kv_view{
                        .kv_row_stride =
                            static_cast<std::size_t>(plan.head_dim),
                        .kv_len = kv_len,
                        .head_dim = plan.head_dim,
                    },
                    plan.scale,
                    attention_fa_writes{.qs = scratch, .out = out_row});
            });
    }

  private:
    static void attention_row(const attention_qkv_rows &rows,
                              const attention_kv_view &view, float scale,
                              const attention_row_writes &writes) {
        const auto dim = static_cast<std::size_t>(view.head_dim);
        const auto len = static_cast<std::size_t>(view.kv_len);
        const auto stride = view.kv_row_stride;

        const std::span<const float> q{rows.q, dim};
        const std::span<const float> k{rows.k, len * stride};
        const std::span<const float> v{rows.v, len * stride};
        const std::span<float> out{writes.out, dim};
        const std::span<float> scores{writes.scores, len};

        for (std::size_t p = 0; p != len; ++p) {
            const std::span<const float> krow = k.subspan(p * stride, dim);
            auto qc = q.begin();
            auto kc = krow.begin();
            float a = 0.0F;

            while (kc != krow.end()) {
                a += *qc++ * *kc++;
            }

            scores.subspan(p, 1).front() = a * scale;
        }

        tensor_view{scores.data(), view.kv_len}.softmax(view.kv_len);

        tensor_view{out.data(), view.head_dim}.fill(
            fill_request{.value = 0.0F, .count = view.head_dim});

        for (std::size_t p = 0; p != len; ++p) {
            const float w = scores.subspan(p, 1).front();
            const std::span<const float> vrow = v.subspan(p * stride, dim);
            auto vc = vrow.begin();
            auto oc = out.begin();

            while (vc != vrow.end()) {
                *oc++ += w * *vc++;
            }
        }
    }

    static void attention_row_fa(const attention_qkv_rows &rows,
                                 const attention_kv_view &view, float scale,
                                 const attention_fa_writes &writes) {
        const auto dim = static_cast<std::size_t>(view.head_dim);
        const auto len = static_cast<std::size_t>(view.kv_len);
        const auto stride = view.kv_row_stride;

        const std::span<const float> q{rows.q, dim};
        const std::span<const float> k{rows.k, len * stride};
        const std::span<const float> v{rows.v, len * stride};
        const std::span<float> qs{writes.qs, dim};
        const std::span<float> out{writes.out, dim};

        float m = fa_init_max;
        float l = 0.0F;
        std::array<float, fa_block> p{};

        std::ranges::transform(q, qs.begin(), [scale](float value) {
            return fa_f16(value * scale);
        });

        std::ranges::fill(out, 0.0F);

        for (int base = 0; base < view.kv_len; base += fa_block) {
            const int end =
                base + fa_block < view.kv_len ? base + fa_block : view.kv_len;

            const int count = end - base;
            float rowmax = fa_init_max;

            for (int c = 0; c < count; ++c) {
                const std::span<const float> krow =
                    k.subspan((static_cast<std::size_t>(base) +
                               static_cast<std::size_t>(c)) *
                                  stride,
                              dim);

                auto qc = qs.begin();
                auto kc = krow.begin();
                float a = 0.0F;

                while (kc != krow.end()) {
                    a += *qc++ * fa_f16(*kc++);
                }

                p.at(c) = a;

                rowmax = std::max(rowmax, a);
            }

            rowmax += fa_max_offset;
            const float mold = m;
            m = rowmax > mold ? rowmax : mold;
            const float em = std::exp(mold - m);
            l *= em;

            std::ranges::transform(out, out.begin(),
                                   [em](float value) { return value * em; });

            for (int c = 0; c < count; ++c) {
                p.at(c) = fa_f16(std::exp(p.at(c) - m));
                l += p.at(c);
            }

            for (int c = 0; c < count; ++c) {
                const std::span<const float> vrow =
                    v.subspan((static_cast<std::size_t>(base) +
                               static_cast<std::size_t>(c)) *
                                  stride,
                              dim);

                const float w = p.at(c);
                auto vc = vrow.begin();
                auto oc = out.begin();

                while (vc != vrow.end()) {
                    *oc++ += w * fa_f16(*vc++);
                }
            }
        }

        const float lrcp = l == 0.0F ? 0.0F : 1.0F / l;

        std::ranges::transform(out, out.begin(),
                               [lrcp](float value) { return value * lrcp; });
    }

    template <typename row_fn>
    static void
    attention_kv_rows(const float *q, const attention_query_shape &shape,
                      float *out, const attention_kv_plan &plan, row_fn row) {
        const int n_q_head = shape.n_q_head;
        const int seq_q = shape.seq_q;

        const auto count = static_cast<std::size_t>(n_q_head) *
                           static_cast<std::size_t>(seq_q) *
                           static_cast<std::size_t>(plan.head_dim);

        const std::span<const float> q_cells{q, count};
        const std::span<float> out_cells{out, count};

        for (int h = 0; h < n_q_head; ++h) {
            const int kv_h = h / plan.group;

            const std::span<const float> kh = plan.k.subspan(
                static_cast<std::size_t>(kv_h) * plan.kv_head_stride);

            const std::span<const float> vh = plan.v.subspan(
                static_cast<std::size_t>(kv_h) * plan.kv_head_stride);

            for (int t = 0; t < seq_q; ++t) {
                const std::size_t offset =
                    (static_cast<std::size_t>(h) * plan.head_stride) +
                    (static_cast<std::size_t>(t) * plan.head_dim);

                const auto width = static_cast<std::size_t>(plan.head_dim);

                row(q_cells.subspan(offset, width).data(), kh.data(), vh.data(),
                    plan.kv_base + t + 1,
                    out_cells.subspan(offset, width).data());
            }
        }
    }
};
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

    const auto head_dim = static_cast<std::size_t>(cache.head_dim);
    const auto heads = static_cast<std::size_t>(cache.n_kv_head);
    const auto rows = static_cast<std::size_t>(seq);

    const std::span<const float> k_rows{k, heads * rows * head_dim};
    const std::span<const float> v_rows{v, heads * rows * head_dim};
    const std::span<float> k_cache{cache.k};
    const std::span<float> v_cache{cache.v};

    for (int h = 0; h < cache.n_kv_head; ++h) {
        for (int t = 0; t < seq; ++t) {
            const std::size_t src_index =
                ((static_cast<std::size_t>(h) * rows) +
                 static_cast<std::size_t>(t)) *
                head_dim;

            const std::size_t dst_index =
                ((static_cast<std::size_t>(h) *
                  static_cast<std::size_t>(cache.max_seq)) +
                 static_cast<std::size_t>(cache.n_kv + t)) *
                head_dim;

            std::ranges::copy(k_rows.subspan(src_index, head_dim),
                              k_cache.subspan(dst_index, head_dim).begin());

            std::ranges::copy(v_rows.subspan(src_index, head_dim),
                              v_cache.subspan(dst_index, head_dim).begin());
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

int kv_cache::attention_kv(const float *q, int n_q_head, int seq_q, float *out,
                           arena &arena) const {
    if (!attention_kv_shape_valid(*this, q, out, n_q_head, seq_q)) {
        return -1;
    }

    auto *scores = static_cast<float *>(
        arena.alloc(static_cast<std::size_t>(n_kv()) * sizeof(float)));

    const attention_query_shape shape{.n_q_head = n_q_head, .seq_q = seq_q};
    const attention_kv_plan plan{*this, shape};
    attention_kv_executor::run(plan, shape, q, out, false, scores);

    return 0;
}

int kv_cache::attention_kv_fa(const float *q, int n_q_head, int seq_q,
                              float *out, arena &arena) const {
    if (!attention_kv_shape_valid(*this, q, out, n_q_head, seq_q)) {
        return -1;
    }

    auto *qs = static_cast<float *>(
        arena.alloc(static_cast<std::size_t>(head_dim()) * sizeof(float)));

    const attention_query_shape shape{.n_q_head = n_q_head, .seq_q = seq_q};
    const attention_kv_plan plan{*this, shape};
    attention_kv_executor::run(plan, shape, q, out, true, qs);

    return 0;
}
} // namespace manotete::inference::ops
