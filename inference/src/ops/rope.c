#include "manotete/inference/ops/rope.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/ops/tensor.h"

// The rotation keeps one cosine and sine pair per element pair, recomputed per
// sequence row from that row's position because a batch may hold positions
// that do not run consecutively (a prefix cache append, for one).

size_t mano_rope_workspace_size(int head_dim) {
    if (head_dim <= 0) {
        return 0U;
    }

    return (size_t)head_dim * sizeof(float);
}

mano_status_t mano_rope_1d(float *x, const int32_t *positions, int n_head,
                           int seq, int head_dim, float freq_base,
                           mano_arena_t *arena) {
    if (x == NULL || positions == NULL || arena == NULL || n_head <= 0 ||
        seq <= 0 || head_dim <= 0 || head_dim % 2 != 0 || freq_base <= 0.0F) {
        return MANO_ERR_INVALID;
    }

    float *cos_sin = NULL;
    const size_t table_bytes = mano_rope_workspace_size(head_dim);

    const mano_status_t status =
        mano_arena_alloc(arena, table_bytes, (void **)&cos_sin);

    if (status != MANO_OK) {
        return status;
    }

    const int half = head_dim / 2;
    const size_t half_size = (size_t)half;
    const float theta_scale = powf(freq_base, -2.0F / (float)head_dim);

    for (int t = 0; t < seq; ++t) {
        float theta = (float)positions[t];

        for (int j = 0; j < half; ++j) {
            const size_t pair = (size_t)j * 2U;

            cos_sin[pair] = cosf(theta);
            cos_sin[pair + 1U] = sinf(theta);
            theta *= theta_scale;
        }

        for (int h = 0; h < n_head; ++h) {
            float *row =
                x + (((size_t)h * (size_t)seq) + (size_t)t) * (size_t)head_dim;

            float *lo = row;
            float *hi = row + half_size;

            for (int j = 0; j < half; ++j) {
                const size_t pair = (size_t)j * 2U;
                const float x0 = lo[j];
                const float x1 = hi[j];
                const float c0 = cos_sin[pair];
                const float c1 = cos_sin[pair + 1U];

                lo[j] = (x0 * c0) - (x1 * c1);
                hi[j] = (x0 * c1) + (x1 * c0);
            }
        }
    }

    return MANO_OK;
}
