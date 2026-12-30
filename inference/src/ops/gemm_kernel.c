#include "manotete/inference/ops/gemm_kernel.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "manotete/inference/ops/dequantizer.h"
#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_state.h"

// The blocked and quantized GEMM kernels. They reproduce the reference GPU
// backend bit for bit, so the accumulation order and the rounding points are
// kept exactly as the reference has them.

// One Q4_K super-block as stored in the file.
typedef struct mano_gemm_q4_k_block {
    uint16_t d;
    uint16_t dmin;
    unsigned char scales[MANO_Q4_K_SCALE_BYTES];
    unsigned char qs[MANO_QUANT_GROUP_SIZE / 2U];
} mano_gemm_q4_k_block_t;

// One Q6_K super-block as stored in the file.
typedef struct mano_gemm_q6_k_block {
    unsigned char ql[MANO_QUANT_GROUP_SIZE / 2U];
    unsigned char qh[MANO_QUANT_GROUP_SIZE / 4U];
    int8_t scales[MANO_QUANT_GROUP_SIZE / 16U];
    uint16_t d;
} mano_gemm_q6_k_block_t;

// Q8_K quantized activations shared by the K-quant dot kernels.
typedef struct mano_gemm_q8_k_block {
    float d;
    int8_t qs[MANO_QUANT_GROUP_SIZE];
    int16_t bsums[MANO_QUANT_GROUP_SIZE / 16U];
} mano_gemm_q8_k_block_t;

typedef struct mano_gemm_inputs {
    const float *x;
    const float *w;
} mano_gemm_inputs_t;

typedef struct mano_gemm_shape {
    int seq;
    int in_dim;
    int row_count;
} mano_gemm_shape_t;

typedef struct mano_gemm_dot_targets {
    float *acc;
    float *acc_min;
} mano_gemm_dot_targets_t;

#define MANO_GEMM_BLOCK_FLOATS 16384
#define MANO_GEMM_BLOCK_MAX_ROWS 64

// The magic-bias rounding trick the reference uses to reach the nearest int
// without a branch.
static int nearest_int(float value) {
    const float rounded = value + 12582912.0F;
    uint32_t bits;
    uint32_t low;

    memcpy(&bits, &rounded, sizeof(bits));
    low = bits & UINT32_C(0x007fffff);
    return (int)low - 0x00400000;
}

static mano_gemm_q8_k_block_t quantize_q8_k(const float *x) {
    mano_gemm_q8_k_block_t y;
    float max = 0.0F;
    float amax = 0.0F;

    memset(&y, 0, sizeof(y));

    for (size_t i = 0; i < MANO_QUANT_GROUP_SIZE; ++i) {
        const float value = x[i];
        const float ax = fabsf(value);

        if (ax > amax) {
            amax = ax;
            max = value;
        }
    }

    if (amax == 0.0F) {
        return y;
    }

    const float iscale = -127.0F / max;

    for (size_t i = 0; i < MANO_QUANT_GROUP_SIZE; ++i) {
        const int q = nearest_int(iscale * x[i]);
        y.qs[i] = (int8_t)(q < 127 ? q : 127);
    }

    for (size_t j = 0; j < MANO_QUANT_GROUP_SIZE / 16U; ++j) {
        int sum = 0;

        for (size_t k = 0; k < 16U; ++k) {
            sum += y.qs[j * 16U + k];
        }

        y.bsums[j] = (int16_t)sum;
    }

    y.d = 1.0F / iscale;
    return y;
}

static void dot_q4_k(const unsigned char *block,
                     const mano_gemm_q8_k_block_t *x,
                     mano_gemm_dot_targets_t target) {
    mano_gemm_q4_k_block_t w;
    int isum = 0;
    int mins = 0;

    memcpy(&w, block, sizeof(w));

    for (int s = 0; s < MANO_QUANT_GROUP_SIZE / 32; ++s) {
        unsigned char sc;
        unsigned char m;
        const size_t half = (size_t)s >> 1U;
        const size_t lane = 32U;
        const unsigned char *chunk = w.qs + (half * lane);
        const int8_t *xc = x->qs + ((size_t)s * lane);
        int dot = 0;

        mano_k4_scale_pair_t pair;

        pair.scale = &sc;
        pair.min = &m;
        mano_quant_scale_min_k4(s, w.scales, pair);

        for (size_t i = 0; i < lane; ++i) {
            const uint32_t byte = (uint32_t)chunk[i];

            const int qv = (int)((((uint32_t)s) & 1U) != 0U ? (byte >> 4U)
                                                            : (byte & 0x0FU));

            dot += qv * (int)xc[i];
        }

        const size_t bs = (size_t)s * 2U;

        isum += (int)sc * dot;
        mins += (int)m * (x->bsums[bs] + x->bsums[bs + 1U]);
    }

    const float d = x->d * mano_quant_fp16_to_fp32(w.d);
    const float dmin = -x->d * mano_quant_fp16_to_fp32(w.dmin);

    *target.acc += d * (float)isum;
    *target.acc_min += dmin * (float)mins;
}

static void dot_q6_k(const unsigned char *block,
                     const mano_gemm_q8_k_block_t *x, float *acc) {
    mano_gemm_q6_k_block_t w;
    int64_t isum = 0;
    int64_t sclsum = 0;

    memcpy(&w, block, sizeof(w));

    for (int s = 0; s < MANO_QUANT_GROUP_SIZE / 16; ++s) {
        const int chunk = s / 8;
        const int base = (s * 16) - (chunk * 128);
        int dot = 0;

        for (int j = 0; j < 16; ++j) {
            const int r = base + j;
            const uint32_t r32 = (uint32_t)r;
            const unsigned char ql = w.ql[(64 * chunk) + (r < 64 ? r : r - 64)];
            const unsigned char qh = w.qh[(32 * chunk) + (int)(r32 & 31U)];
            const uint32_t lo6 = (uint32_t)ql;
            const uint32_t hi6 = (uint32_t)qh;

            const uint32_t u6 = (r < 64 ? (lo6 & 0x0FU) : (lo6 >> 4U)) |
                                ((((hi6 >> (2U * (r32 >> 5U))) & 3U)) << 4U);

            dot += (int)u6 * (int)x->qs[(s * 16) + j];
        }

        const int8_t sc = w.scales[s];

        isum += (int64_t)sc * (int64_t)dot;
        sclsum += (int64_t)sc * (int64_t)x->bsums[s];
    }

    const float d = x->d * mano_quant_fp16_to_fp32(w.d);

    *acc += d * (float)(isum - (32 * sclsum));
}

static void matmul_rows(mano_gemm_inputs_t src, mano_gemm_shape_t shape,
                        float *out, int out_stride) {
    const size_t in_dim = (size_t)shape.in_dim;
    const size_t stride = (size_t)out_stride;
    int r = 0;

    for (; r + 4 <= shape.row_count; r += 4) {
        const size_t row = (size_t)r * in_dim;
        const float *w0 = src.w + row;
        const float *w1 = src.w + row + in_dim;
        const float *w2 = src.w + row + (2U * in_dim);
        const float *w3 = src.w + row + (3U * in_dim);

        for (int s = 0; s < shape.seq; ++s) {
            const float *xs = src.x + (size_t)s * in_dim;
            float a0 = 0.0F;
            float a1 = 0.0F;
            float a2 = 0.0F;
            float a3 = 0.0F;

            for (size_t i = 0; i < in_dim; ++i) {
                const float xv = xs[i];

                a0 += xv * w0[i];
                a1 += xv * w1[i];
                a2 += xv * w2[i];
                a3 += xv * w3[i];
            }

            const size_t base = (size_t)s * stride + (size_t)r;

            out[base] = a0;
            out[base + 1U] = a1;
            out[base + 2U] = a2;
            out[base + 3U] = a3;
        }
    }

    for (; r < shape.row_count; ++r) {
        const float *wr = src.w + (size_t)r * in_dim;

        for (int s = 0; s < shape.seq; ++s) {
            const float *xs = src.x + (size_t)s * in_dim;
            float a = 0.0F;

            for (size_t i = 0; i < in_dim; ++i) {
                a += xs[i] * wr[i];
            }

            out[(size_t)s * stride + (size_t)r] = a;
        }
    }
}

size_t mano_gemm_block_bytes(mano_weight_type_t type) {
    switch (type) {
    case MANO_WEIGHT_TYPE_Q4_K:
        return MANO_Q4_K_BLOCK_BYTES;
    case MANO_WEIGHT_TYPE_Q6_K:
        return MANO_Q6_K_BLOCK_BYTES;
    default:
        return 0U;
    }
}

int mano_gemm_row_block(int in_dim) {
    int rows = MANO_GEMM_BLOCK_FLOATS / in_dim;

    if (rows < 1) {
        rows = 1;
    }

    if (rows > MANO_GEMM_BLOCK_MAX_ROWS) {
        rows = MANO_GEMM_BLOCK_MAX_ROWS;
    }

    return rows;
}

bool mano_gemm_args_valid(const float *x, const void *weights, const float *out,
                          mano_weight_type_t type, mano_linear_shape_t shape) {
    return x != NULL && weights != NULL && out != NULL && shape.seq > 0 &&
           shape.in_dim > 0 && shape.out_dim > 0 &&
           (unsigned)type <= (unsigned)MANO_WEIGHT_TYPE_Q6_K;
}

mano_status_t mano_gemm_quantized(const float *x, const void *weights,
                                  mano_weight_type_t type,
                                  mano_linear_shape_t shape, float *out,
                                  mano_arena_t *scratch) {
    const int nb = shape.in_dim / MANO_QUANT_GROUP_SIZE;
    const size_t groups = (size_t)nb;
    const size_t in = (size_t)shape.in_dim;
    const size_t block_count = (size_t)shape.seq * groups;
    mano_gemm_q8_k_block_t *xb = NULL;

    mano_status_t status = mano_arena_alloc(
        scratch, block_count * sizeof(mano_gemm_q8_k_block_t), (void **)&xb);

    if (status != MANO_OK) {
        return status;
    }

    for (int s = 0; s < shape.seq; ++s) {
        for (int b = 0; b < nb; ++b) {
            xb[(size_t)s * groups + (size_t)b] = quantize_q8_k(
                x + ((size_t)s * in) + ((size_t)b * MANO_QUANT_GROUP_SIZE));
        }
    }

    const size_t bytes_per_block = mano_gemm_block_bytes(type);

    if (bytes_per_block == 0U) {
        return MANO_ERR_UNSUPPORTED;
    }

    const unsigned char *bytes = (const unsigned char *)weights;

    for (int s = 0; s < shape.seq; ++s) {
        float *os = out + (size_t)s * (size_t)shape.out_dim;
        const mano_gemm_q8_k_block_t *xs = xb + (size_t)s * groups;

        for (int o = 0; o < shape.out_dim; ++o) {
            const unsigned char *wb =
                bytes + (size_t)o * groups * bytes_per_block;

            float acc = 0.0F;
            float acc_min = 0.0F;

            for (int b = 0; b < nb; ++b) {
                const unsigned char *block = wb + (size_t)b * bytes_per_block;
                const mano_gemm_q8_k_block_t *xg = &xs[b];

                if (type == MANO_WEIGHT_TYPE_Q4_K) {
                    mano_gemm_dot_targets_t target;

                    target.acc = &acc;
                    target.acc_min = &acc_min;
                    dot_q4_k(block, xg, target);
                } else {
                    dot_q6_k(block, xg, &acc);
                }
            }

            os[o] = acc + acc_min;
        }
    }

    return MANO_OK;
}

mano_status_t mano_gemm_blocked(const float *x, const void *weights,
                                mano_weight_type_t type,
                                mano_linear_shape_t shape, float *out,
                                mano_arena_t *scratch,
                                mano_linear_options_t options) {
    const size_t in = (size_t)shape.in_dim;
    const int rows = mano_gemm_row_block(shape.in_dim);
    float *ws = NULL;
    mano_dequantizer_t *decoder = mano_dequantizer_create();
    mano_status_t status = MANO_OK;

    if (decoder == NULL) {
        return MANO_ERR_ALLOC;
    }

    status = mano_arena_alloc(scratch, (size_t)rows * in * sizeof(float),
                              (void **)&ws);

    if (status != MANO_OK) {
        mano_dequantizer_destroy(decoder);
        return status;
    }

    const float *x_view = x;

    if (options.round_input) {
        float *rounded = NULL;
        const size_t count = (size_t)shape.seq * in;

        status =
            mano_arena_alloc(scratch, count * sizeof(float), (void **)&rounded);

        if (status != MANO_OK) {
            mano_dequantizer_destroy(decoder);
            return status;
        }

        for (size_t i = 0; i < count; ++i) {
            rounded[i] = mano_quant_fp16_to_fp32(mano_quant_fp32_to_fp16(x[i]));
        }

        x_view = rounded;
    }

    mano_dequantizer_set_output(decoder, ws);

    for (int o0 = 0; o0 < shape.out_dim; o0 += rows) {
        const int remaining = shape.out_dim - o0;
        const int rc = rows < remaining ? rows : remaining;

        status = mano_dequantizer_run_rows(decoder, type, weights,
                                           (uint64_t)shape.in_dim, (uint64_t)o0,
                                           (uint64_t)rc);

        if (status != MANO_OK) {
            mano_dequantizer_destroy(decoder);
            return status;
        }

        const size_t wr_count = (size_t)rc * in;

        if (options.round_weights) {
            for (size_t i = 0; i < wr_count; ++i) {
                ws[i] = mano_quant_fp16_to_fp32(mano_quant_fp32_to_fp16(ws[i]));
            }
        }

        mano_gemm_inputs_t inputs;
        mano_gemm_shape_t matmul;

        inputs.x = x_view;
        inputs.w = ws;
        matmul.seq = shape.seq;
        matmul.in_dim = shape.in_dim;
        matmul.row_count = rc;
        matmul_rows(inputs, matmul, out + (size_t)o0, shape.out_dim);
    }

    mano_dequantizer_destroy(decoder);
    return MANO_OK;
}
