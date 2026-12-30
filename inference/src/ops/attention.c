#include "manotete/inference/ops/attention.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/tensor_view.h"

// The cache is laid out as [n_kv_head, max_seq, head_dim] for keys and then
// values, matching the reference GPU cache so one upload feeds either path.
// Only the scalar attention path is ported; the flash attention variant was
// never reachable from the C surface and is dropped.

struct mano_kv_cache {
    int n_kv_head;
    int max_seq;
    int head_dim;
    int n_kv;
    float *k;
    float *v;
};

typedef struct mano_attention_plan {
    int head_dim;
    float scale;
    int group;
    size_t head_stride;
    size_t kv_head_stride;
    int kv_base;
    const float *k;
    const float *v;
} mano_attention_plan_t;

mano_kv_cache_t *mano_kv_cache_create(void) {
    return calloc(1U, sizeof(mano_kv_cache_t));
}

void mano_kv_cache_destroy(mano_kv_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    free(cache->k);
    free(cache->v);
    free(cache);
}

static void kv_cache_release_buffers(mano_kv_cache_t *cache) {
    free(cache->k);
    free(cache->v);
    cache->k = NULL;
    cache->v = NULL;
}

mano_status_t mano_kv_cache_init(mano_kv_cache_t *cache, int n_kv_head,
                                 int max_seq, int head_dim) {
    if (cache == NULL || n_kv_head <= 0 || max_seq <= 0 || head_dim <= 0) {
        return MANO_ERR_INVALID;
    }

    const size_t heads = (size_t)n_kv_head;
    const size_t positions = (size_t)max_seq;
    const size_t width = (size_t)head_dim;

    if (heads > SIZE_MAX / positions ||
        (heads * positions) > SIZE_MAX / width ||
        (heads * positions * width) > SIZE_MAX / sizeof(float)) {
        return MANO_ERR_ALLOC;
    }

    const size_t count = heads * positions * width;
    float *k = malloc(count * sizeof(float));
    float *v = malloc(count * sizeof(float));

    if (k == NULL || v == NULL) {
        free(k);
        free(v);
        return MANO_ERR_ALLOC;
    }

    kv_cache_release_buffers(cache);
    cache->k = k;
    cache->v = v;
    cache->n_kv_head = n_kv_head;
    cache->max_seq = max_seq;
    cache->head_dim = head_dim;
    cache->n_kv = 0;
    return MANO_OK;
}

mano_status_t mano_kv_cache_append(mano_kv_cache_t *cache, const float *k,
                                   const float *v, int seq, int *out_position) {
    if (cache == NULL || k == NULL || v == NULL || out_position == NULL) {
        return MANO_ERR_INVALID;
    }

    if (cache->k == NULL || cache->v == NULL || seq <= 0 ||
        seq > cache->max_seq - cache->n_kv) {
        return MANO_ERR_INVALID;
    }

    const size_t width = (size_t)cache->head_dim;
    const size_t rows = (size_t)seq;

    for (int h = 0; h < cache->n_kv_head; ++h) {
        for (int t = 0; t < seq; ++t) {
            const size_t src_index = ((size_t)h * rows + (size_t)t) * width;

            const size_t dst_index = ((size_t)h * (size_t)cache->max_seq +
                                      (size_t)(cache->n_kv + t)) *
                                     width;

            memcpy(cache->k + dst_index, k + src_index, width * sizeof(float));
            memcpy(cache->v + dst_index, v + src_index, width * sizeof(float));
        }
    }

    cache->n_kv += seq;
    *out_position = cache->n_kv;
    return MANO_OK;
}

void mano_kv_cache_reset(mano_kv_cache_t *cache) {
    if (cache == NULL) {
        return;
    }

    cache->n_kv = 0;
}

void mano_kv_cache_set_n_kv(mano_kv_cache_t *cache, int n_kv) {
    if (cache == NULL) {
        return;
    }

    if (n_kv < 0) {
        n_kv = 0;
    } else if (n_kv > cache->max_seq) {
        n_kv = cache->max_seq;
    }

    cache->n_kv = n_kv;
}

int mano_kv_cache_n_kv_head(const mano_kv_cache_t *cache) {
    return cache == NULL ? 0 : cache->n_kv_head;
}

int mano_kv_cache_max_seq(const mano_kv_cache_t *cache) {
    return cache == NULL ? 0 : cache->max_seq;
}

int mano_kv_cache_head_dim(const mano_kv_cache_t *cache) {
    return cache == NULL ? 0 : cache->head_dim;
}

int mano_kv_cache_n_kv(const mano_kv_cache_t *cache) {
    return cache == NULL ? 0 : cache->n_kv;
}

float *mano_kv_cache_keys(mano_kv_cache_t *cache) {
    return cache == NULL ? NULL : cache->k;
}

const float *mano_kv_cache_keys_const(const mano_kv_cache_t *cache) {
    return cache == NULL ? NULL : cache->k;
}

float *mano_kv_cache_values(mano_kv_cache_t *cache) {
    return cache == NULL ? NULL : cache->v;
}

const float *mano_kv_cache_values_const(const mano_kv_cache_t *cache) {
    return cache == NULL ? NULL : cache->v;
}

// The softmax of the score row, in the same float arithmetic as the tensor
// view's kernel so both paths round identically.
static void attention_softmax(float *scores, int count) {
    float max = scores[0];
    double sum = 0.0;

    for (int i = 1; i < count; ++i) {
        if (scores[i] > max) {
            max = scores[i];
        }
    }

    for (int i = 0; i < count; ++i) {
        const float e = expf(scores[i] - max);
        scores[i] = e;
        sum += (double)e;
    }

    const float inv = (float)(1.0 / sum);

    for (int i = 0; i < count; ++i) {
        scores[i] *= inv;
    }
}

// Scores one query row against `kv_len` keys, softmaxes in place and
// accumulates the weighted values. `k_head` and `v_head` start at the first
// row of the cached head, so row `p` sits at `p * head_dim`.
static void attention_row(const float *q_row, const float *k_head,
                          const float *v_head, int head_dim, int kv_len,
                          float scale, float *out_row, float *scores) {
    const size_t dim = (size_t)head_dim;
    const size_t len = (size_t)kv_len;

    for (size_t p = 0; p < len; ++p) {
        const float *krow = k_head + p * dim;
        float a = 0.0F;

        for (size_t i = 0; i < dim; ++i) {
            a += q_row[i] * krow[i];
        }

        scores[p] = a * scale;
    }

    attention_softmax(scores, kv_len);

    for (size_t i = 0; i < dim; ++i) {
        out_row[i] = 0.0F;
    }

    for (size_t p = 0; p < len; ++p) {
        const float w = scores[p];
        const float *vrow = v_head + p * dim;

        for (size_t i = 0; i < dim; ++i) {
            out_row[i] += w * vrow[i];
        }
    }
}

mano_status_t mano_kv_cache_attention_kv(const mano_kv_cache_t *cache,
                                         const float *q, int n_q_head,
                                         int seq_q, float *out,
                                         mano_arena_t *arena) {
    if (cache == NULL || q == NULL || out == NULL || arena == NULL ||
        cache->k == NULL || cache->v == NULL || cache->head_dim <= 0 ||
        cache->n_kv_head <= 0 || n_q_head <= 0 || seq_q <= 0 ||
        n_q_head % cache->n_kv_head != 0 || seq_q > cache->n_kv) {
        return MANO_ERR_INVALID;
    }

    float *scores = NULL;

    const mano_status_t status = mano_arena_alloc(
        arena, (size_t)cache->n_kv * sizeof(float), (void **)&scores);

    if (status != MANO_OK) {
        return status;
    }

    mano_attention_plan_t plan;

    plan.head_dim = cache->head_dim;
    plan.scale = 1.0F / sqrtf((float)cache->head_dim);
    plan.group = n_q_head / cache->n_kv_head;
    plan.head_stride = (size_t)seq_q * (size_t)cache->head_dim;
    plan.kv_head_stride = (size_t)cache->max_seq * (size_t)cache->head_dim;
    plan.kv_base = cache->n_kv - seq_q;
    plan.k = cache->k;
    plan.v = cache->v;

    for (int h = 0; h < n_q_head; ++h) {
        const int kv_h = h / plan.group;
        const float *kh = plan.k + (size_t)kv_h * plan.kv_head_stride;
        const float *vh = plan.v + (size_t)kv_h * plan.kv_head_stride;

        for (int t = 0; t < seq_q; ++t) {
            const size_t offset = (size_t)h * plan.head_stride +
                                  (size_t)t * (size_t)plan.head_dim;

            attention_row(q + offset, kh, vh, plan.head_dim,
                          plan.kv_base + t + 1, plan.scale, out + offset,
                          scores);
        }
    }

    return MANO_OK;
}
