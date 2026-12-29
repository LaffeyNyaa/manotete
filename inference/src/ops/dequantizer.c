#include "manotete/inference/ops/dequantizer.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/ops/gemm_kernel.h"
#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_state.h"

// The dequantizer widens stored blocks into single precision values. The
// nibble and scale extraction is the reference layout of the K-quant formats,
// so the arithmetic follows the reference expression by expression.

typedef struct mano_dequant_q4_k_block {
    uint16_t d;
    uint16_t dmin;
    unsigned char scales[MANO_Q4_K_SCALE_BYTES];
    unsigned char qs[MANO_QUANT_GROUP_SIZE / 2U];
} mano_dequant_q4_k_block_t;

typedef struct mano_dequant_q6_k_block {
    unsigned char ql[MANO_QUANT_GROUP_SIZE / 2U];
    unsigned char qh[MANO_QUANT_GROUP_SIZE / 4U];
    int8_t scales[MANO_QUANT_GROUP_SIZE / 16U];
    uint16_t d;
} mano_dequant_q6_k_block_t;

struct mano_dequantizer {
    float *out;
};

static mano_status_t dequant_f32(float *out, const void *data,
                                 uint64_t element_count) {
    if (data == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    if (element_count > (uint64_t)(SIZE_MAX / sizeof(float))) {
        return MANO_ERR_INVALID;
    }

    if (data != (const void *)out) {
        memcpy(out, data, (size_t)element_count * sizeof(float));
    }

    return MANO_OK;
}

static mano_status_t dequant_f16(float *out, const void *data,
                                 uint64_t element_count) {
    if (data == NULL || out == NULL) {
        return MANO_ERR_INVALID;
    }

    const unsigned char *source = (const unsigned char *)data;

    for (uint64_t i = 0; i < element_count; ++i) {
        uint16_t bits;
        memcpy(&bits, source + (size_t)i * 2U, sizeof(bits));
        out[i] = mano_quant_fp16_to_fp32(bits);
    }

    return MANO_OK;
}

static mano_status_t dequant_q4_k(float *out, const void *blocks,
                                  uint64_t element_count) {
    if (blocks == NULL || out == NULL ||
        element_count % MANO_QUANT_GROUP_SIZE != 0) {
        return MANO_ERR_INVALID;
    }

    const uint64_t block_count = element_count / MANO_QUANT_GROUP_SIZE;
    const unsigned char *cursor = (const unsigned char *)blocks;
    float *out_cursor = out;

    for (uint64_t i = 0; i < block_count; ++i) {
        mano_dequant_q4_k_block_t block;

        memcpy(&block, cursor, sizeof(block));
        cursor += sizeof(block);

        const float d = mano_quant_fp16_to_fp32(block.d);
        const float min = mano_quant_fp16_to_fp32(block.dmin);
        int is = 0;
        unsigned char sc = 0;
        unsigned char m = 0;

        for (int j = 0; j < MANO_QUANT_GROUP_SIZE; j += 64) {
            mano_k4_scale_pair_t pair;
            float d1;
            float m1;
            float d2;
            float m2;

            pair.scale = &sc;
            pair.min = &m;
            mano_quant_scale_min_k4(is + 0, block.scales, pair);
            d1 = d * (float)sc;
            m1 = min * (float)m;

            mano_quant_scale_min_k4(is + 1, block.scales, pair);
            d2 = d * (float)sc;
            m2 = min * (float)m;

            const size_t nibbles = (size_t)(j / 64) * 32U;

            for (size_t k = 0; k < 32U; ++k) {
                const unsigned char byte = block.qs[nibbles + k];
                *out_cursor++ = (d1 * (float)(byte & 0xFU)) - m1;
            }

            for (size_t k = 0; k < 32U; ++k) {
                const unsigned char byte = block.qs[nibbles + k];
                *out_cursor++ = (d2 * (float)(byte >> 4U)) - m2;
            }

            is += 2;
        }
    }

    return MANO_OK;
}

static mano_status_t dequant_q6_k(float *out, const void *blocks,
                                  uint64_t element_count) {
    if (blocks == NULL || out == NULL ||
        element_count % MANO_QUANT_GROUP_SIZE != 0) {
        return MANO_ERR_INVALID;
    }

    const uint64_t block_count = element_count / MANO_QUANT_GROUP_SIZE;
    const unsigned char *cursor = (const unsigned char *)blocks;

    for (uint64_t i = 0; i < block_count; ++i) {
        mano_dequant_q6_k_block_t block;

        memcpy(&block, cursor, sizeof(block));
        cursor += sizeof(block);

        const float d = mano_quant_fp16_to_fp32(block.d);

        for (size_t n = 0; n < MANO_QUANT_GROUP_SIZE; n += 128U) {
            const unsigned char *lo = block.ql + (n / 2U);
            const unsigned char *hi = block.ql + (n / 2U) + 32U;
            const unsigned char *nib = block.qh + (n / 4U);
            const int8_t *scales = block.scales + (n / 16U);
            float *o0 = out + ((size_t)i * MANO_QUANT_GROUP_SIZE) + n;
            float *o1 = o0 + 32U;
            float *o2 = o0 + 64U;
            float *o3 = o0 + 96U;

            for (size_t l = 0; l < 32U; ++l) {
                const size_t is = l / 16U;
                const uint32_t q0 = (uint32_t)lo[l];
                const uint32_t q32 = (uint32_t)hi[l];
                const uint32_t h = (uint32_t)nib[l];
                const uint32_t u1 = (q0 & 0xFU) | ((h & 3U) << 4U);
                const uint32_t u2 = (q32 & 0xFU) | (((h >> 2U) & 3U) << 4U);
                const uint32_t u3 = (q0 >> 4U) | (((h >> 4U) & 3U) << 4U);
                const uint32_t u4 = (q32 >> 4U) | (((h >> 6U) & 3U) << 4U);
                const int q1 = (int)u1 - 32;
                const int q2 = (int)u2 - 32;
                const int q3 = (int)u3 - 32;
                const int q4 = (int)u4 - 32;
                const float c0 = d * (float)scales[is * 2U];
                const float c2 = d * (float)scales[(is * 2U) + 1U];
                const float c4 = d * (float)scales[(is * 2U) + 2U];
                const float c6 = d * (float)scales[(is * 2U) + 3U];

                *o0++ = c0 * (float)q1;
                *o1++ = c2 * (float)q2;
                *o2++ = c4 * (float)q3;
                *o3++ = c6 * (float)q4;
            }
        }
    }

    return MANO_OK;
}

static mano_status_t dequant_run(float *out, mano_weight_type_t type,
                                 const void *blocks, uint64_t element_count) {
    if (out == NULL || blocks == NULL) {
        return MANO_ERR_INVALID;
    }

    switch (type) {
    case MANO_WEIGHT_TYPE_F32:
        return dequant_f32(out, blocks, element_count);
    case MANO_WEIGHT_TYPE_F16:
        return dequant_f16(out, blocks, element_count);
    case MANO_WEIGHT_TYPE_Q4_K:
        return dequant_q4_k(out, blocks, element_count);
    case MANO_WEIGHT_TYPE_Q6_K:
        return dequant_q6_k(out, blocks, element_count);
    default:
        return MANO_ERR_UNSUPPORTED;
    }
}

static mano_status_t dequant_rows_range(float *dst, mano_weight_type_t type,
                                        const void *weights, uint64_t row_elems,
                                        uint64_t row_begin,
                                        uint64_t row_count) {
    if (weights == NULL || dst == NULL || row_elems == 0 || row_count == 0) {
        return MANO_ERR_INVALID;
    }

    // The product can overflow for absurd extents, so the span is checked
    // before any pointer arithmetic.
    if (row_begin > (UINT64_MAX / row_elems) ||
        row_count > (UINT64_MAX / row_elems)) {
        return MANO_ERR_RANGE;
    }

    const uint64_t start = row_begin * row_elems;
    const uint64_t end = start + (row_count * row_elems);

    if (end < start ||
        (uint64_t)(end - start) > (uint64_t)(SIZE_MAX / sizeof(float))) {
        return MANO_ERR_RANGE;
    }

    const size_t count = (size_t)(end - start);

    switch (type) {
    case MANO_WEIGHT_TYPE_F32: {
        const float *source = (const float *)weights;
        memcpy(dst, source + start, count * sizeof(float));
        return MANO_OK;
    }

    case MANO_WEIGHT_TYPE_F16: {
        const unsigned char *source = (const unsigned char *)weights;
        const uint16_t *halfs = (const uint16_t *)(const void *)(source);

        for (size_t i = 0; i < count; ++i) {
            uint16_t bits;
            memcpy(&bits, halfs + start + i, sizeof(bits));
            dst[i] = mano_quant_fp16_to_fp32(bits);
        }

        return MANO_OK;
    }
    case MANO_WEIGHT_TYPE_Q4_K:
    case MANO_WEIGHT_TYPE_Q6_K: {
        const size_t block_bytes = mano_gemm_block_bytes(type);
        const uint64_t first_block = start / MANO_QUANT_GROUP_SIZE;
        const uint64_t last_block = (end - 1U) / MANO_QUANT_GROUP_SIZE;
        const unsigned char *blocks = (const unsigned char *)weights;
        float tmp[MANO_QUANT_GROUP_SIZE];

        for (uint64_t b = first_block; b <= last_block; ++b) {
            const unsigned char *cursor = blocks + b * block_bytes;

            if (type == MANO_WEIGHT_TYPE_Q4_K) {
                (void)dequant_q4_k(tmp, cursor, MANO_QUANT_GROUP_SIZE);
            } else {
                (void)dequant_q6_k(tmp, cursor, MANO_QUANT_GROUP_SIZE);
            }

            const uint64_t block_begin = b * MANO_QUANT_GROUP_SIZE;
            const uint64_t block_end = block_begin + MANO_QUANT_GROUP_SIZE;
            const uint64_t lo = block_begin < start ? start : block_begin;
            const uint64_t hi = block_end < end ? block_end : end;

            memcpy(dst + (lo - start), tmp + (lo - block_begin),
                   (size_t)(hi - lo) * sizeof(float));
        }

        return MANO_OK;
    }
    default:
        return MANO_ERR_UNSUPPORTED;
    }
}

mano_dequantizer_t *mano_dequantizer_create(void) {
    mano_dequantizer_t *dequantizer = malloc(sizeof(mano_dequantizer_t));

    if (dequantizer == NULL) {
        return NULL;
    }

    dequantizer->out = NULL;
    return dequantizer;
}

void mano_dequantizer_destroy(mano_dequantizer_t *dequantizer) {
    free(dequantizer);
}

void mano_dequantizer_set_output(mano_dequantizer_t *dequantizer, float *out) {
    if (dequantizer == NULL) {
        return;
    }

    dequantizer->out = out;
}

mano_status_t mano_dequantizer_run(mano_dequantizer_t *dequantizer,
                                   mano_weight_type_t type, const void *blocks,
                                   uint64_t element_count) {
    if (dequantizer == NULL) {
        return MANO_ERR_INVALID;
    }

    return dequant_run(dequantizer->out, type, blocks, element_count);
}

mano_status_t mano_dequantizer_run_rows(mano_dequantizer_t *dequantizer,
                                        mano_weight_type_t type,
                                        const void *weights, uint64_t row_elems,
                                        uint64_t row_begin,
                                        uint64_t row_count) {
    if (dequantizer == NULL) {
        return MANO_ERR_INVALID;
    }

    return dequant_rows_range(dequantizer->out, type, weights, row_elems,
                              row_begin, row_count);
}
