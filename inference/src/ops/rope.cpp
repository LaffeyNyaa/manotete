#include "mano/inference/ops/rope.h"

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace mano::inference::ops {

namespace {

int rope_apply(float *x, const std::int32_t *const pos[3],
               const int sections[3], int n_head, int seq, int head_dim,
               float freq_base, arena &arena) {
    float *cache =
        static_cast<float *>(arena.alloc(rope_workspace_size(head_dim)));

    if (cache == nullptr) {
        return -2;
    }

    const int half = head_dim / 2;

    const float theta_scale =
        powf(freq_base, -2.0f / static_cast<float>(head_dim));

    for (int t = 0; t < seq; ++t) {
        float theta[3];

        for (int c = 0; c < 3; ++c) {
            theta[c] = static_cast<float>(pos[c][t]);
        }

        int bounds[3];
        bounds[0] = sections[0];
        bounds[1] = sections[0] + sections[1];
        bounds[2] = head_dim / 2;

        for (int j = 0; j < half; ++j) {
            int c = 0;

            while (j >= bounds[c]) {
                ++c;
            }

            cache[2 * j] = cosf(theta[c]);
            cache[2 * j + 1] = sinf(theta[c]);
            theta[0] *= theta_scale;
            theta[1] *= theta_scale;
            theta[2] *= theta_scale;
        }

        for (int h = 0; h < n_head; ++h) {
            float *row = x + (static_cast<std::size_t>(h) * seq + t) * head_dim;

            for (int j = 0; j < half; ++j) {
                const float x0 = row[j];
                const float x1 = row[half + j];
                row[j] = x0 * cache[2 * j] - x1 * cache[2 * j + 1];
                row[half + j] = x0 * cache[2 * j + 1] + x1 * cache[2 * j];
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

    const std::int32_t *pos[3] = {positions, positions, positions};
    const int sections[3] = {head_dim / 2, 0, 0};

    return rope_apply(x, pos, sections, n_head, seq, head_dim, freq_base,
                      arena);
}

int rope_mrope(float *x, const std::int32_t *pos_t, const std::int32_t *pos_h,
               const std::int32_t *pos_w, const int sections[3], int n_head,
               int seq, int head_dim, float freq_base, arena &arena) {
    if (x == nullptr || pos_t == nullptr || pos_h == nullptr ||
        pos_w == nullptr || sections == nullptr || n_head <= 0 || seq <= 0 ||
        head_dim <= 0 || head_dim % 2 != 0 || freq_base <= 0.0f ||
        sections[0] <= 0 || sections[1] < 0 || sections[2] < 0 ||
        sections[0] + sections[1] + sections[2] != head_dim / 2) {
        return -1;
    }

    const std::int32_t *pos[3] = {pos_t, pos_h, pos_w};

    return rope_apply(x, pos, sections, n_head, seq, head_dim, freq_base,
                      arena);
}

} // namespace mano::inference::ops
