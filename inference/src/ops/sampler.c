#include "manotete/inference/ops/sampler.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/ops/sampler_types.h"

// The chain reproduces the llama.cpp sampler order exactly, including the
// Mersenne Twister draw stream, so a fixed seed yields the same token as the
// reference implementation. The generator is the standard MT19937 with the
// reference seeding (multiplier 1812433253, the 397 twist, the tempering
// masks), kept here because the C standard library has no random engine.

#define MT_STATE_SIZE 624U
#define MT_PERIOD 397U
#define MT_SEED_MULTIPLIER 1812433253U

typedef struct mano_sampler_candidate {
    int32_t id;
    float logit;
    float p;
} mano_sampler_candidate_t;

struct mano_sampler {
    mano_sampler_params_t params;
    uint32_t mt[MT_STATE_SIZE];
    uint32_t mt_index;
    mano_sampler_candidate_t *candidates;
    uint32_t *counts;
    float *penalized;
    uint32_t *stamps;
    uint32_t stamp_epoch;
    int32_t *ring;
    size_t ring_head;
    size_t ring_count;
    uint32_t size;
    int32_t selected;
};

static void mt_seed(mano_sampler_t *sampler, uint32_t seed) {
    uint32_t *mt = sampler->mt;

    mt[0] = seed;

    for (uint32_t i = 1; i < MT_STATE_SIZE; ++i) {
        // The low 32 bits of the product, as the reference wraps them.
        mt[i] = MT_SEED_MULTIPLIER * (mt[i - 1U] ^ (mt[i - 1U] >> 30U)) + i;
    }

    sampler->mt_index = MT_STATE_SIZE;
}

static void mt_twist(mano_sampler_t *sampler) {
    uint32_t *mt = sampler->mt;

    for (uint32_t i = 0; i < MT_STATE_SIZE; ++i) {
        const uint32_t upper = mt[i] & 0x80000000U;
        const uint32_t lower = mt[(i + 1U) % MT_STATE_SIZE] & 0x7fffffffU;
        const uint32_t combined = upper | lower;
        const uint32_t shifted = combined >> 1U;

        const uint32_t twisted =
            (combined & 1U) != 0U ? (shifted ^ 0x9908b0dfU) : shifted;

        mt[i] = mt[(i + MT_PERIOD) % MT_STATE_SIZE] ^ twisted;
    }

    sampler->mt_index = 0U;
}

static uint32_t mt_next(mano_sampler_t *sampler) {
    if (sampler->mt_index >= MT_STATE_SIZE) {
        mt_twist(sampler);
    }

    uint32_t y = sampler->mt[sampler->mt_index];

    sampler->mt_index++;
    y ^= y >> 11U;
    y ^= (y << 7U) & 0x9d2c5680U;
    y ^= (y << 15U) & 0xefc60000U;
    y ^= y >> 18U;
    return y;
}

// Maps 53 bits of two consecutive draws into [0, 1), the reference uniform
// distribution's own arithmetic.
static double sampler_uniform(mano_sampler_t *sampler) {
    const uint64_t first = (uint64_t)mt_next(sampler);
    const uint64_t second = (uint64_t)mt_next(sampler);
    const uint64_t high_part = second << 21U;
    const uint64_t low_part = first >> 11U;
    const uint64_t combined = high_part + low_part;

    return (double)combined * 0x1.0p-53;
}

static bool penalties_disabled(const mano_sampler_params_t *params) {
    return params->penalty_last_n == 0 ||
           (params->penalty_repeat == 1.0F && params->penalty_freq == 0.0F &&
            params->penalty_present == 0.0F);
}

static bool candidate_before(const mano_sampler_candidate_t *left,
                             const mano_sampler_candidate_t *right) {
    // The id tie-break keeps equal logits in one fixed order between runs.
    if (left->logit != right->logit) {
        return left->logit > right->logit;
    }

    return left->id < right->id;
}

static void heap_sift_down(mano_sampler_candidate_t *heap, size_t start,
                           size_t count) {
    size_t root = start;

    for (;;) {
        const size_t left = (root * 2U) + 1U;

        if (left >= count) {
            break;
        }

        size_t swap = root;

        if (candidate_before(&heap[swap], &heap[left])) {
            swap = left;
        }

        if (left + 1U < count &&
            candidate_before(&heap[swap], &heap[left + 1U])) {
            swap = left + 1U;
        }

        if (swap == root) {
            break;
        }

        const mano_sampler_candidate_t tmp = heap[root];

        heap[root] = heap[swap];
        heap[swap] = tmp;
        root = swap;
    }
}

static void heap_sift_up(mano_sampler_candidate_t *heap, size_t index) {
    while (index > 0U) {
        const size_t parent = (index - 1U) / 2U;

        if (!candidate_before(&heap[parent], &heap[index])) {
            break;
        }

        const mano_sampler_candidate_t tmp = heap[parent];

        heap[parent] = heap[index];
        heap[index] = tmp;
        index = parent;
    }
}

static void heap_make(mano_sampler_candidate_t *heap, size_t count) {
    if (count < 2U) {
        return;
    }

    // The last non-leaf is the parent of the last element.
    for (size_t i = (count - 2U) / 2U + 1U; i > 0U; --i) {
        heap_sift_down(heap, i - 1U, count);
    }
}

// Removes the top candidate to `heap[count - 1]`, as the reference pop does.
static void heap_pop(mano_sampler_candidate_t *heap, size_t count) {
    if (count < 2U) {
        return;
    }

    const mano_sampler_candidate_t top = heap[0];

    heap[0] = heap[count - 1U];
    heap[count - 1U] = top;
    heap_sift_down(heap, 0U, count - 1U);
}

static void heap_sort(mano_sampler_candidate_t *heap, size_t count) {
    for (size_t tail = count; tail > 1U; --tail) {
        heap_pop(heap, tail);
    }
}

// Sorts the whole candidate array into compare order. Equal ids are distinct
// candidates, so the order between them is whatever the sort left behind; the
// insertion sort matches the reference's sorted output for the top-k stream.
static void candidate_sort(mano_sampler_candidate_t *cells, size_t count) {
    for (size_t i = 1U; i < count; ++i) {
        const mano_sampler_candidate_t key = cells[i];
        size_t j = i;

        while (j > 0U && candidate_before(&key, &cells[j - 1U])) {
            cells[j] = cells[j - 1U];
            --j;
        }

        cells[j] = key;
    }
}

static void sampler_apply_penalties(mano_sampler_t *sampler) {
    sampler->stamp_epoch++;

    if (sampler->stamp_epoch == 0U) {
        for (uint32_t i = 0; i < sampler->params.vocab_size; ++i) {
            sampler->stamps[i] = 0U;
        }

        sampler->stamp_epoch = 1U;
    }

    const size_t capacity = (size_t)sampler->params.penalty_last_n;

    for (size_t i = 0; i < sampler->ring_count; ++i) {
        const int32_t token =
            sampler->ring[(sampler->ring_head + i) % capacity];

        const size_t index = (size_t)token;

        if (sampler->stamps[index] == sampler->stamp_epoch) {
            continue;
        }

        sampler->stamps[index] = sampler->stamp_epoch;

        const uint32_t count = sampler->counts[index];

        if (sampler->penalized[index] <= 0.0F) {
            sampler->penalized[index] *= sampler->params.penalty_repeat;
        } else {
            sampler->penalized[index] /= sampler->params.penalty_repeat;
        }

        sampler->penalized[index] -=
            ((float)count * sampler->params.penalty_freq) +
            ((float)(count > 0U) * sampler->params.penalty_present);
    }
}

static void sampler_apply_top_k(mano_sampler_t *sampler, const float *logits) {
    const uint32_t vocab_size = sampler->params.vocab_size;

    if (sampler->params.top_k <= 0) {
        for (uint32_t i = 0; i < vocab_size; ++i) {
            sampler->candidates[i].id = (int32_t)i;
            sampler->candidates[i].logit = logits[i];
            sampler->candidates[i].p = 0.0F;
        }

        sampler->size = vocab_size;
        return;
    }

    uint32_t k = (uint32_t)sampler->params.top_k;

    if (k > vocab_size) {
        k = vocab_size;
    }

    for (uint32_t i = 0; i < k; ++i) {
        sampler->candidates[i].id = (int32_t)i;
        sampler->candidates[i].logit = logits[i];
        sampler->candidates[i].p = 0.0F;
    }

    heap_make(sampler->candidates, k);

    for (uint32_t i = k; i < vocab_size; ++i) {
        mano_sampler_candidate_t next;

        next.id = (int32_t)i;
        next.logit = logits[i];
        next.p = 0.0F;

        if (candidate_before(&next, &sampler->candidates[0])) {
            heap_pop(sampler->candidates, k);
            sampler->candidates[k - 1U] = next;
            heap_sift_up(sampler->candidates, k - 1U);
        }
    }

    heap_sort(sampler->candidates, k);
    sampler->size = k;
}

static void sampler_apply_top_p(mano_sampler_t *sampler) {
    if (sampler->params.top_p >= 1.0F || sampler->size == 0) {
        return;
    }

    mano_sampler_candidate_t *chain = sampler->candidates;
    const uint32_t limit = sampler->size;
    float max = chain[0].logit;

    for (uint32_t i = 1; i < limit; ++i) {
        if (chain[i].logit > max) {
            max = chain[i].logit;
        }
    }

    float cum_sum = 0.0F;

    for (uint32_t i = 0; i < limit; ++i) {
        chain[i].p = expf(chain[i].logit - max);
        cum_sum += chain[i].p;
    }

    for (uint32_t i = 0; i < limit; ++i) {
        chain[i].p /= cum_sum;
    }

    candidate_sort(chain, limit);

    float sum = 0.0F;
    uint32_t last_idx = limit;
    uint32_t kept = 0;

    for (uint32_t i = 0; i < limit; ++i) {
        sum += chain[i].p;

        if (sum >= sampler->params.top_p &&
            ((size_t)kept + 1U) >= sampler->params.top_p_min_keep) {
            last_idx = kept + 1U;
            break;
        }

        ++kept;
    }

    sampler->size = last_idx;
}

static void sampler_apply_temp(mano_sampler_t *sampler) {
    if (sampler->params.temperature <= 0.0F) {
        uint32_t max_i = 0;
        float max_l = sampler->candidates[0].logit;

        for (uint32_t i = 1; i < sampler->size; ++i) {
            if (sampler->candidates[i].logit > max_l) {
                sampler->candidates[max_i].logit = -INFINITY;
                max_i = i;
                max_l = sampler->candidates[i].logit;
            } else {
                sampler->candidates[i].logit = -INFINITY;
            }
        }

        return;
    }

    for (uint32_t i = 0; i < sampler->size; ++i) {
        sampler->candidates[i].logit /= sampler->params.temperature;
    }
}

static void sampler_apply_dist(mano_sampler_t *sampler) {
    mano_sampler_candidate_t *chain = sampler->candidates;
    const uint32_t limit = sampler->size;

    if (limit == 0) {
        sampler->selected = -1;
        return;
    }

    sampler->selected = 0;

    if (limit == 1) {
        // The draw is thrown away but keeps the stream aligned with the
        // reference chain, which always draws before it looks at candidates.
        (void)sampler_uniform(sampler);
        chain[0].p = 1.0F;
        return;
    }

    float max_l = chain[0].logit;

    for (uint32_t i = 1; i < limit; ++i) {
        if (chain[i].logit > max_l) {
            max_l = chain[i].logit;
        }
    }

    double sum_cum = 0.0;

    for (uint32_t i = 0; i < limit; ++i) {
        const float p = expf(chain[i].logit - max_l);
        chain[i].p = p;
        sum_cum += (double)p;
    }

    const double rnd = sampler_uniform(sampler);
    const double sum_tgt = sum_cum * rnd;
    double sum_run = 0.0;
    bool found = false;

    for (uint32_t i = 0; i < limit; ++i) {
        if (!found) {
            sum_run += (double)chain[i].p;

            if (sum_run >= sum_tgt) {
                sampler->selected = (int32_t)i;
                found = true;
            }
        }

        chain[i].p = (float)((double)chain[i].p / sum_cum);
    }

    if (!found) {
        sampler->selected = (int32_t)limit - 1;
    }
}

mano_sampler_t *mano_sampler_create(mano_sampler_params_t params) {
    if (params.vocab_size == 0U || params.penalty_last_n < 0 ||
        params.top_k < 0) {
        return NULL;
    }

    mano_sampler_t *sampler = calloc(1U, sizeof(mano_sampler_t));

    if (sampler == NULL) {
        return NULL;
    }

    const size_t vocab_size = (size_t)params.vocab_size;

    sampler->params = params;
    sampler->selected = -1;
    sampler->candidates = malloc(vocab_size * sizeof(*sampler->candidates));
    sampler->counts = calloc(vocab_size, sizeof(*sampler->counts));
    sampler->penalized = malloc(vocab_size * sizeof(*sampler->penalized));
    sampler->stamps = calloc(vocab_size, sizeof(*sampler->stamps));

    if (sampler->candidates == NULL || sampler->counts == NULL ||
        sampler->penalized == NULL || sampler->stamps == NULL) {
        mano_sampler_destroy(sampler);
        return NULL;
    }

    if (params.penalty_last_n > 0) {
        sampler->ring =
            calloc((size_t)params.penalty_last_n, sizeof(*sampler->ring));

        if (sampler->ring == NULL) {
            mano_sampler_destroy(sampler);
            return NULL;
        }
    }

    mt_seed(sampler, params.seed);
    sampler->mt_index = MT_STATE_SIZE;

    return sampler;
}

void mano_sampler_destroy(mano_sampler_t *sampler) {
    if (sampler == NULL) {
        return;
    }

    free(sampler->candidates);
    free(sampler->counts);
    free(sampler->penalized);
    free(sampler->stamps);
    free(sampler->ring);
    free(sampler);
}

void mano_sampler_reset(mano_sampler_t *sampler) {
    if (sampler == NULL) {
        return;
    }

    for (uint32_t i = 0; i < sampler->params.vocab_size; ++i) {
        sampler->counts[i] = 0U;
    }

    sampler->ring_head = 0U;
    sampler->ring_count = 0U;
    sampler->selected = -1;
    mt_seed(sampler, sampler->params.seed);
    sampler->mt_index = MT_STATE_SIZE;
}

mano_status_t mano_sampler_apply(mano_sampler_t *sampler, const float *logits) {
    if (sampler == NULL || logits == NULL) {
        return MANO_ERR_INVALID;
    }

    const uint32_t vocab_size = sampler->params.vocab_size;
    const float *source = logits;

    if (!penalties_disabled(&sampler->params)) {
        memcpy(sampler->penalized, logits, (size_t)vocab_size * sizeof(float));
        sampler_apply_penalties(sampler);
        source = sampler->penalized;
    }

    sampler->selected = -1;
    sampler_apply_top_k(sampler, source);
    sampler_apply_top_p(sampler);

    if (sampler->size > 0U) {
        sampler_apply_temp(sampler);
        sampler_apply_dist(sampler);
    }

    return MANO_OK;
}

void mano_sampler_accept(mano_sampler_t *sampler, int32_t token) {
    if (sampler == NULL || sampler->params.penalty_last_n == 0 || token < 0 ||
        (uint32_t)token >= sampler->params.vocab_size) {
        return;
    }

    const size_t capacity = (size_t)sampler->params.penalty_last_n;

    if (sampler->ring_count >= capacity) {
        const int32_t old = sampler->ring[sampler->ring_head];

        sampler->counts[old]--;
        sampler->ring_head = (sampler->ring_head + 1U) % capacity;
        sampler->ring_count--;
    }

    sampler->ring[(sampler->ring_head + sampler->ring_count) % capacity] =
        token;

    sampler->counts[token]++;
    sampler->ring_count++;
}

mano_status_t mano_sampler_token(const mano_sampler_t *sampler,
                                 int32_t *out_token) {
    if (sampler == NULL || out_token == NULL) {
        return MANO_ERR_INVALID;
    }

    if (sampler->selected < 0) {
        return MANO_ERR_STATE;
    }

    *out_token = sampler->candidates[sampler->selected].id;
    return MANO_OK;
}
