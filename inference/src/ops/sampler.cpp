#include "manotete/inference/ops/sampler.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <random>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace manotete::inference::ops {
namespace {
// The id tie-break keeps sampling deterministic: equal logits must not swap
// places between runs.
template <typename candidate>
bool compare_candidate(const candidate &left, const candidate &right) {
    if (left.logit != right.logit) {
        return left.logit > right.logit;
    }

    return left.id < right.id;
}

bool penalties_disabled(const sampler_params &params) {
    return params.penalty_last_n == 0 ||
           (params.penalty_repeat == 1.0F && params.penalty_freq == 0.0F &&
            params.penalty_present == 0.0F);
}
} // namespace

struct sampler::impl {
    struct candidate {
        std::int32_t id;
        float logit;
        float p;
    };

    explicit impl(const sampler_params &init_params)
        : params(init_params), rng(init_params.seed),
          candidates(init_params.vocab_size),
          counts(init_params.vocab_size, 0U), penalized(init_params.vocab_size),
          stamps(init_params.vocab_size, 0U) {
        if (init_params.penalty_last_n > 0) {
            ring.resize(static_cast<std::size_t>(init_params.penalty_last_n));
        }
    }

    void apply_penalties();
    void apply_top_k(const float *logits);
    void apply_top_p();
    void apply_temp();
    void apply_dist();
    double uniform();

    sampler_params params;
    std::mt19937 rng;
    std::vector<candidate> candidates;
    std::vector<std::uint32_t> counts;
    std::vector<float> penalized;
    std::vector<std::uint32_t> stamps;
    std::uint32_t stamp_epoch = 0;
    std::vector<std::int32_t> ring;
    std::size_t ring_head = 0;
    std::size_t ring_count = 0;
    std::uint32_t size = 0;
    std::int32_t selected = -1;
};

/// @throws std::invalid_argument on failure.
sampler::sampler(const sampler_params &params) {
    if (params.vocab_size == 0 || params.penalty_last_n < 0 ||
        params.top_k < 0) {
        throw std::invalid_argument("invalid sampler parameters");
    }

    impl_ = std::make_unique<impl>(params);
}

sampler::~sampler() = default;

sampler::sampler(sampler &&other) noexcept = default;
sampler &sampler::operator=(sampler &&other) noexcept = default;

void sampler::reset() {
    impl &chain = *impl_;
    std::ranges::fill(chain.counts, 0U);
    chain.ring_head = 0;
    chain.ring_count = 0;
    chain.selected = -1;
    chain.rng.seed(chain.params.seed);
}

double sampler::impl::uniform() {
    const std::uint64_t first = rng();
    const std::uint64_t second = rng();
    const std::uint64_t high_part = second << std::uint64_t{21};
    const std::uint64_t low_part = first >> std::uint64_t{11};
    const std::uint64_t combined = high_part + low_part;
    return static_cast<double>(combined) * 0x1.0p-53;
}

void sampler::impl::apply_penalties() {
    if (++stamp_epoch == 0U) {
        std::ranges::fill(stamps, 0U);
        stamp_epoch = 1U;
    }

    const std::size_t capacity = ring.size();

    for (std::size_t i = 0; i < ring_count; ++i) {
        const std::int32_t token = ring.at((ring_head + i) % capacity);
        const auto index = static_cast<std::size_t>(token);

        if (stamps.at(index) == stamp_epoch) {
            continue;
        }

        stamps.at(index) = stamp_epoch;

        const std::uint32_t count = counts.at(index);

        if (penalized.at(index) <= 0.0F) {
            penalized.at(index) *= params.penalty_repeat;
        } else {
            penalized.at(index) /= params.penalty_repeat;
        }

        penalized.at(index) -=
            (static_cast<float>(count) * params.penalty_freq) +
            (static_cast<float>(count > 0) * params.penalty_present);
    }
}

void sampler::impl::apply_top_k(const float *logits) {
    const std::uint32_t vocab_size = params.vocab_size;

    const std::span<const float> cells{logits,
                                       static_cast<std::size_t>(vocab_size)};

    if (params.top_k <= 0) {
        auto lc = cells.begin();

        for (std::uint32_t i = 0; i < vocab_size; ++i) {
            candidates.at(i) = candidate{
                .id = static_cast<std::int32_t>(i),
                .logit = *lc++,
                .p = 0.0F,
            };
        }

        size = vocab_size;
        return;
    }

    auto k = static_cast<std::uint32_t>(params.top_k);

    k = std::min(k, vocab_size);

    auto lc = cells.begin();

    for (std::uint32_t i = 0; i < k; ++i) {
        candidates.at(i) = candidate{
            .id = static_cast<std::int32_t>(i),
            .logit = *lc++,
            .p = 0.0F,
        };
    }

    const std::span<candidate> heap{candidates.data(), k};
    auto begin = heap.begin();
    auto end = heap.end();

    std::make_heap(begin, end, compare_candidate<candidate>);

    for (std::uint32_t i = k; i < vocab_size; ++i) {
        const candidate next{
            .id = static_cast<std::int32_t>(i),
            .logit = *lc++,
            .p = 0.0F,
        };

        if (compare_candidate(next, *begin)) {
            std::pop_heap(begin, end, compare_candidate<candidate>);
            *(end - 1) = next;
            std::push_heap(begin, end, compare_candidate<candidate>);
        }
    }

    std::sort_heap(begin, end, compare_candidate<candidate>);
    size = k;
}

void sampler::impl::apply_top_p() {
    if (params.top_p >= 1.0F || size == 0) {
        return;
    }

    const std::span<candidate> chain{candidates.data(), size};
    const std::uint32_t limit = size;

    const float max =
        std::ranges::max_element(chain, {}, &candidate::logit)->logit;

    float cum_sum = 0.0F;

    for (candidate &cell : chain) {
        cell.p = std::exp(cell.logit - max);
        cum_sum += cell.p;
    }

    for (candidate &cell : chain) {
        cell.p /= cum_sum;
    }

    std::ranges::sort(chain, compare_candidate<candidate>);

    float sum = 0.0F;
    std::uint32_t last_idx = limit;
    std::uint32_t kept = 0;

    for (const candidate &cell : chain) {
        sum += cell.p;

        if (sum >= params.top_p && (kept + 1U) >= params.top_p_min_keep) {
            last_idx = kept + 1U;
            break;
        }

        ++kept;
    }

    size = last_idx;
}

void sampler::impl::apply_temp() {
    if (params.temperature <= 0.0F) {
        std::uint32_t max_i = 0;
        float max_l = candidates.at(0).logit;

        for (std::uint32_t i = 1; i < size; ++i) {
            if (candidates.at(i).logit > max_l) {
                candidates.at(max_i).logit = -INFINITY;
                max_i = i;
                max_l = candidates.at(i).logit;
            } else {
                candidates.at(i).logit = -INFINITY;
            }
        }

        return;
    }

    for (std::uint32_t i = 0; i < size; ++i) {
        candidates.at(i).logit /= params.temperature;
    }
}

void sampler::impl::apply_dist() {
    const std::span<candidate> chain{candidates.data(), size};
    const std::uint32_t limit = size;

    if (limit == 0) {
        selected = -1;
        return;
    }

    selected = 0;

    if (limit == 1) {
        // The draw is thrown away but keeps the stream aligned with the
        // reference chain, which always draws before it looks at candidates.
        (void)uniform();
        chain.front().p = 1.0F;
        return;
    }

    const float max_l =
        std::ranges::max_element(chain, {}, &candidate::logit)->logit;

    double sum_cum = 0.0;

    for (candidate &cell : chain) {
        const float p = std::exp(cell.logit - max_l);
        cell.p = p;
        sum_cum += p;
    }

    const double rnd = uniform();
    const double sum_tgt = sum_cum * rnd;

    double sum_run = 0.0;
    std::uint32_t i = 0;
    bool found = false;

    for (candidate &cell : chain) {
        if (!found) {
            sum_run += cell.p;

            if (sum_run >= sum_tgt) {
                selected = static_cast<std::int32_t>(i);
                found = true;
            }
        }

        cell.p = static_cast<float>(static_cast<double>(cell.p) / sum_cum);
        ++i;
    }

    if (!found) {
        selected = static_cast<std::int32_t>(limit) - 1;
    }
}

/// @throws std::invalid_argument on failure.
void sampler::apply(const float *logits) {
    impl &chain = *impl_;

    if (logits == nullptr || chain.params.vocab_size == 0) {
        throw std::invalid_argument("invalid logits");
    }

    const std::uint32_t vocab_size = chain.params.vocab_size;
    const float *source = logits;

    if (!penalties_disabled(chain.params)) {
        std::memcpy(chain.penalized.data(), logits,
                    static_cast<std::size_t>(vocab_size) * sizeof(float));

        chain.apply_penalties();
        source = chain.penalized.data();
    }

    chain.selected = -1;

    chain.apply_top_k(source);
    chain.apply_top_p();

    if (chain.size > 0) {
        chain.apply_temp();
        chain.apply_dist();
    }
}

std::optional<std::int32_t> sampler::token() const {
    if (impl_->selected < 0) {
        return std::nullopt;
    }

    return impl_->candidates.at(impl_->selected).id;
}

void sampler::accept(std::int32_t token) {
    impl &chain = *impl_;

    if (chain.params.penalty_last_n == 0 || token < 0 ||
        std::cmp_greater_equal(token, chain.params.vocab_size)) {
        return;
    }

    const auto capacity = static_cast<std::size_t>(chain.params.penalty_last_n);

    if (chain.ring_count >= capacity) {
        const std::int32_t old = chain.ring.at(chain.ring_head);
        chain.counts.at(old)--;
        chain.ring_head = (chain.ring_head + 1) % capacity;
        chain.ring_count--;
    }

    chain.ring.at((chain.ring_head + chain.ring_count) % capacity) = token;
    chain.counts.at(token)++;
    chain.ring_count++;
}
} // namespace manotete::inference::ops
