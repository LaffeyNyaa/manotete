#include "manotete/inference/ops/rope.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>

namespace manotete::inference::ops {
namespace {
struct rope_shape {
    int n_head;
    int seq;
    int head_dim;
};

int rope_apply(float *x, std::span<const std::int32_t *const> pos,
               std::span<const int> sections, const rope_shape &shape,
               float freq_base, arena &arena) {
    const int n_head = shape.n_head;
    const int seq = shape.seq;
    const int head_dim = shape.head_dim;

    auto *cache =
        static_cast<float *>(arena.alloc(rope_workspace_size(head_dim)));

    const int half = head_dim / 2;
    const auto half_size = static_cast<std::size_t>(half);
    const std::span<float> cos_sin{cache, static_cast<std::size_t>(head_dim)};

    const std::span<float> cells{x, static_cast<std::size_t>(n_head) *
                                        static_cast<std::size_t>(seq) *
                                        static_cast<std::size_t>(head_dim)};

    const float theta_scale =
        powf(freq_base, -2.0f / static_cast<float>(head_dim));

    for (int t = 0; t < seq; ++t) {
        std::array<float, 3> theta{};

        for (int c = 0; c < 3; ++c) {
            theta.at(c) = static_cast<float>(
                *std::next(pos.subspan(static_cast<std::size_t>(c), 1).front(),
                           static_cast<std::ptrdiff_t>(t)));
        }

        const int section_x = sections.subspan(0, 1).front();
        const int section_y = sections.subspan(1, 1).front();

        const std::array<int, 3> bounds = {
            section_x,
            section_x + section_y,
            head_dim / 2,
        };

        for (int j = 0; j < half; ++j) {
            int c = 0;

            while (j >= bounds.at(c)) {
                ++c;
            }

            const std::size_t pair = static_cast<std::size_t>(j) * 2u;
            cos_sin.subspan(pair, 1).front() = cosf(theta.at(c));
            cos_sin.subspan(pair + 1u, 1).front() = sinf(theta.at(c));
            theta.at(0) *= theta_scale;
            theta.at(1) *= theta_scale;
            theta.at(2) *= theta_scale;
        }

        for (int h = 0; h < n_head; ++h) {
            const std::span<float> row = cells.subspan(
                ((static_cast<std::size_t>(h) * static_cast<std::size_t>(seq)) +
                 static_cast<std::size_t>(t)) *
                    static_cast<std::size_t>(head_dim),
                static_cast<std::size_t>(head_dim));

            const std::span<float> lo = row.subspan(0, half_size);
            const std::span<float> hi = row.subspan(half_size, half_size);

            for (int j = 0; j < half; ++j) {
                const auto idx = static_cast<std::size_t>(j);
                const std::size_t pair = idx * 2u;
                const float x0 = lo.subspan(idx, 1).front();
                const float x1 = hi.subspan(idx, 1).front();
                const float c0 = cos_sin.subspan(pair, 1).front();
                const float c1 = cos_sin.subspan(pair + 1u, 1).front();

                lo.subspan(idx, 1).front() = (x0 * c0) - (x1 * c1);
                hi.subspan(idx, 1).front() = (x0 * c1) + (x1 * c0);
            }
        }
    }

    return 0;
}
} // namespace

std::size_t rope_workspace_size(int head_dim) {
    if (head_dim <= 0) {
        return 0;
    }

    return static_cast<std::size_t>(head_dim) * sizeof(float);
}

int rope_1d(float *x, const std::int32_t *positions, int n_head, int seq,
            int head_dim, float freq_base, arena &arena) {
    if (x == nullptr || positions == nullptr || n_head <= 0 || seq <= 0 ||
        head_dim <= 0 || head_dim % 2 != 0 || freq_base <= 0.0f) {
        return -1;
    }

    const std::array<const std::int32_t *, 3> pos = {
        positions,
        positions,
        positions,
    };

    const std::array<int, 3> sections = {head_dim / 2, 0, 0};
    const rope_shape shape{.n_head = n_head, .seq = seq, .head_dim = head_dim};

    return rope_apply(x, pos, sections, shape, freq_base, arena);
}
} // namespace manotete::inference::ops
