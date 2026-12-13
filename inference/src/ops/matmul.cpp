#include "manotete/inference/ops/matmul.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_state.h"

namespace manotete::inference::ops {
std::uint32_t matmul_tile_rows(weight_type type, std::uint32_t out_dim) {
    return type == weight_type::Q4K && out_dim >= 1024u ? 32u : 8u;
}

std::uint32_t matmul_wave_rows(weight_type type, std::uint32_t out_dim) {
    return matmul_tile_rows(type, out_dim) / 8u;
}

std::uint32_t matmul_groups(weight_type type, std::uint32_t out_dim) {
    const std::uint32_t rows = matmul_tile_rows(type, out_dim);
    return (out_dim + rows - 1u) / rows;
}

std::uint32_t matmul_seq_tile(weight_type type, std::uint32_t out_dim,
                              std::uint32_t rows) {
    const bool quantized = type == weight_type::Q4K || type == weight_type::Q6K;
    return quantized && out_dim >= 1024u && rows > 1u ? 4u : 1u;
}

std::uint32_t matmul_seq_groups(weight_type type, std::uint32_t out_dim,
                                std::uint32_t rows) {
    const std::uint32_t tile = matmul_seq_tile(type, out_dim, rows);
    return (rows + tile - 1u) / tile;
}

namespace {
constexpr int matmul_block_floats = 16384;
constexpr int matmul_block_max_rows = 64;

struct q8_k_block {
    float d;
    std::array<std::int8_t, quant_group_size> qs;
    std::array<std::int16_t, quant_group_size / 16> bsums;
};

std::size_t matmul_block_bytes(weight_type type) {
    switch (type) {
    case weight_type::Q4K:
        return q4_k_block_bytes;
    case weight_type::Q6K:
        return q6_k_block_bytes;
    default:
        return 0;
    }
}

int matmul_row_block(int in_dim) {
    int rows = std::max(matmul_block_floats / in_dim, 1);
    rows = std::min(rows, matmul_block_max_rows);

    return rows;
}

bool matmul_args_valid(const float *x, const void *weights, const float *out,
                       weight_type type, int seq, int in_dim, int out_dim) {
    return x != nullptr && weights != nullptr && out != nullptr && seq > 0 &&
           in_dim > 0 && out_dim > 0 &&
           static_cast<unsigned>(type) <=
               static_cast<unsigned>(weight_type::Q6K);
}

struct gemm_inputs {
    const float *x;
    const float *w;
};

struct gemm_shape {
    int seq;
    int in_dim;
    int row_count;
};

void matmul_rows(gemm_inputs src, gemm_shape shape, float *out,
                 int out_stride) {
    int r = 0;

    for (; r + 4 <= shape.row_count; r += 4) {
        const float *w0 = src.w + (static_cast<std::size_t>(r) * shape.in_dim);
        const float *w1 = w0 + shape.in_dim;
        const float *w2 = w1 + shape.in_dim;
        const float *w3 = w2 + shape.in_dim;

        for (int s = 0; s < shape.seq; ++s) {
            const float *xs =
                src.x + (static_cast<std::size_t>(s) * shape.in_dim);

            float a0 = 0.0f;
            float a1 = 0.0f;
            float a2 = 0.0f;
            float a3 = 0.0f;

            for (int i = 0; i < shape.in_dim; ++i) {
                const float xv = xs[i];
                a0 += xv * w0[i];
                a1 += xv * w1[i];
                a2 += xv * w2[i];
                a3 += xv * w3[i];
            }

            out[(static_cast<std::size_t>(s) * out_stride) + r] = a0;
            out[(static_cast<std::size_t>(s) * out_stride) + r + 1] = a1;
            out[(static_cast<std::size_t>(s) * out_stride) + r + 2] = a2;
            out[(static_cast<std::size_t>(s) * out_stride) + r + 3] = a3;
        }
    }

    for (; r < shape.row_count; ++r) {
        const float *wr = src.w + (static_cast<std::size_t>(r) * shape.in_dim);

        for (int s = 0; s < shape.seq; ++s) {
            const float *xs =
                src.x + (static_cast<std::size_t>(s) * shape.in_dim);

            float a = 0.0f;

            for (int i = 0; i < shape.in_dim; ++i) {
                a += xs[i] * wr[i];
            }

            out[(static_cast<std::size_t>(s) * out_stride) + r] = a;
        }
    }
}

int matmul_nearest_int(float value) {
    float rounded = value + 12582912.0f;
    int bits;
    std::memcpy(&bits, &rounded, sizeof(bits));

    const std::uint32_t low =
        static_cast<std::uint32_t>(bits) & UINT32_C(0x007fffff);

    return static_cast<int>(low) - 0x00400000;
}

void matmul_quantize_q8_k(const float *x, q8_k_block *y) {
    float max = 0.0f;
    float amax = 0.0f;

    for (int j = 0; j < quant_group_size; ++j) {
        const float ax = fabsf(x[j]);

        if (ax > amax) {
            amax = ax;
            max = x[j];
        }
    }

    if (amax == 0.0f) {
        y->d = 0.0f;
        memset(y->qs.data(), 0, quant_group_size);
        memset(y->bsums.data(), 0, sizeof(y->bsums));
        return;
    }

    const float iscale = -127.0f / max;

    for (int j = 0; j < quant_group_size; ++j) {
        const int q = matmul_nearest_int(iscale * x[j]);
        y->qs[j] = static_cast<std::int8_t>(q < 127 ? q : 127);
    }

    for (int j = 0; j < quant_group_size / 16; ++j) {
        int sum = 0;

        for (int k = 0; k < 16; ++k) {
            sum += y->qs[(j * 16) + k];
        }

        y->bsums[j] = static_cast<std::int16_t>(sum);
    }

    y->d = 1.0f / iscale;
}

struct dot_targets {
    float *acc;
    float *acc_min;
};

void matmul_dot_q4_k(const std::uint8_t *block, const q8_k_block *x,
                     dot_targets target) {
    q4_k_block w{};
    std::memcpy(&w, block, sizeof(w));
    int isum = 0;
    int mins = 0;

    for (int s = 0; s < quant_group_size / 32; ++s) {
        std::uint8_t sc = 0;
        std::uint8_t m = 0;

        quant_scale_min_k4(s, w.scales.data(),
                           k4_scale_pair{.scale = &sc, .min = &m});

        const std::uint32_t half = static_cast<std::uint32_t>(s) >> 1u;

        const std::uint8_t *chunk =
            w.qs.data() + (static_cast<std::size_t>(half) * 32u);

        int dot = 0;

        for (int j = 0; j < 32; ++j) {
            const auto byte = static_cast<std::uint32_t>(chunk[j]);

            const int qv = static_cast<int>(
                (static_cast<std::uint32_t>(s) & 1u) != 0u ? (byte >> 4u)
                                                           : (byte & 0x0Fu));

            dot += qv * x->qs[(s * 32) + j];
        }

        const std::size_t bs = static_cast<std::size_t>(s) * 2u;

        isum += static_cast<int>(sc) * dot;
        mins += static_cast<int>(m) * (x->bsums[bs] + x->bsums[bs + 1u]);
    }

    const float d = x->d * fp16_to_fp32(w.d);
    const float dmin = -x->d * fp16_to_fp32(w.dmin);
    *target.acc += d * static_cast<float>(isum);
    *target.acc_min += dmin * static_cast<float>(mins);
}

void matmul_dot_q6_k(const std::uint8_t *block, const q8_k_block *x,
                     float *acc) {
    q6_k_block w{};
    std::memcpy(&w, block, sizeof(w));
    std::int64_t isum = 0;
    std::int64_t sclsum = 0;

    for (int s = 0; s < quant_group_size / 16; ++s) {
        const int chunk = s / 8;
        const int base = (s * 16) - (chunk * 128);
        int dot = 0;

        for (int j = 0; j < 16; ++j) {
            const int r = base + j;
            const auto r32 = static_cast<std::uint32_t>(r);
            const std::uint8_t ql = w.ql[(64 * chunk) + (r < 64 ? r : r - 64)];
            const std::uint8_t qh = w.qh[(32 * chunk) + (r32 & 31u)];
            const auto lo6 = static_cast<std::uint32_t>(ql);
            const auto hi6 = static_cast<std::uint32_t>(qh);

            const std::uint32_t u6 = (r < 64 ? (lo6 & 0x0Fu) : (lo6 >> 4u)) |
                                     (((hi6 >> (2u * (r32 >> 5u))) & 3u) << 4u);

            dot += static_cast<int>(u6) * x->qs[(s * 16) + j];
        }

        const std::int8_t sc = w.scales[s];

        isum += static_cast<std::int64_t>(sc) * dot;
        sclsum += static_cast<std::int64_t>(sc) * x->bsums[s];
    }

    const float d = x->d * fp16_to_fp32(w.d);
    *acc += d * static_cast<float>(isum - (32 * sclsum));
}

struct linear_shape {
    int seq;
    int in_dim;
    int out_dim;
};

int linear_quant(const float *x, const void *weights, weight_type type,
                 linear_shape shape, float *out, arena &arena) {
    const int nb = shape.in_dim / quant_group_size;

    auto *xb = static_cast<q8_k_block *>(
        arena.alloc(static_cast<std::size_t>(shape.seq) *
                    static_cast<std::size_t>(nb) * sizeof(q8_k_block)));

    for (int s = 0; s < shape.seq; ++s) {
        for (int b = 0; b < nb; ++b) {
            matmul_quantize_q8_k(
                x +
                    (static_cast<std::size_t>(s) *
                     static_cast<std::size_t>(shape.in_dim)) +
                    (static_cast<std::size_t>(b) * quant_group_size),
                &xb[(static_cast<std::size_t>(s) * nb) + b]);
        }
    }

    const std::size_t block_bytes = matmul_block_bytes(type);

    for (int s = 0; s < shape.seq; ++s) {
        float *os = out + (static_cast<std::size_t>(s) *
                           static_cast<std::size_t>(shape.out_dim));

        const q8_k_block *xs = xb + (static_cast<std::size_t>(s) * nb);

        for (int o = 0; o < shape.out_dim; ++o) {
            const std::uint8_t *wb =
                static_cast<const std::uint8_t *>(weights) +
                (static_cast<std::size_t>(o) * static_cast<std::size_t>(nb) *
                 block_bytes);

            float acc = 0.0f;
            float acc_min = 0.0f;

            for (int b = 0; b < nb; ++b) {
                if (type == weight_type::Q4K) {
                    matmul_dot_q4_k(
                        wb + (static_cast<std::size_t>(b) * block_bytes),
                        &xs[b], dot_targets{.acc = &acc, .acc_min = &acc_min});
                } else {
                    matmul_dot_q6_k(
                        wb + (static_cast<std::size_t>(b) * block_bytes),
                        &xs[b], &acc);
                }
            }

            os[o] = acc + acc_min;
        }
    }

    return 0;
}
} // namespace

int weight_dequant_rows(const void *weights, weight_type type,
                        std::uint64_t row_elems, const row_window &rows,
                        float *dst) {
    if (weights == nullptr || dst == nullptr || row_elems == 0 ||
        rows.row_count == 0) {
        return -1;
    }

    const std::uint64_t start = rows.row_begin * row_elems;
    const std::uint64_t end = start + (rows.row_count * row_elems);

    switch (type) {
    case weight_type::F32:
        std::memcpy(dst, static_cast<const float *>(weights) + start,
                    static_cast<std::size_t>(end - start) * sizeof(float));

        return 0;

    case weight_type::F16: {
        const std::uint16_t *src =
            static_cast<const std::uint16_t *>(weights) + start;

        for (std::uint64_t i = 0; i < end - start; ++i) {
            dst[i] = fp16_to_fp32(src[i]);
        }

        return 0;
    }
    case weight_type::Q4K:
    case weight_type::Q6K: {
        const std::size_t block_bytes = matmul_block_bytes(type);
        const std::uint64_t first_block = start / quant_group_size;
        const std::uint64_t last_block = (end - 1) / quant_group_size;
        const auto *blocks = static_cast<const std::uint8_t *>(weights);
        std::array<float, quant_group_size> tmp{};

        for (std::uint64_t b = first_block; b <= last_block; ++b) {
            if (type == weight_type::Q4K) {
                dequantize_q4_k(blocks + (b * block_bytes), quant_group_size,
                                tmp.data());
            } else {
                dequantize_q6_k(blocks + (b * block_bytes), quant_group_size,
                                tmp.data());
            }

            const std::uint64_t block_begin = b * quant_group_size;
            const std::uint64_t block_end = block_begin + quant_group_size;
            const std::uint64_t lo = block_begin < start ? start : block_begin;
            const std::uint64_t hi = block_end < end ? block_end : end;

            std::memcpy(dst + (lo - start), tmp.data() + (lo - block_begin),
                        static_cast<std::size_t>(hi - lo) * sizeof(float));
        }

        return 0;
    }
    default:
        return -1;
    }
}

int linear(const float *x, const void *weights, weight_type type, int seq,
           int in_dim, int out_dim, float *out, arena &arena) {
    if (!matmul_args_valid(x, weights, out, type, seq, in_dim, out_dim)) {
        return -1;
    }

    if ((type == weight_type::Q4K || type == weight_type::Q6K) &&
        in_dim % quant_group_size == 0) {
        return linear_quant(
            x, weights, type,
            linear_shape{.seq = seq, .in_dim = in_dim, .out_dim = out_dim}, out,
            arena);
    }

    return linear_f16(x, weights, type, seq, in_dim, out_dim, out, arena);
}

int linear_f16(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim, float *out, arena &arena) {
    if (!matmul_args_valid(x, weights, out, type, seq, in_dim, out_dim)) {
        return -1;
    }

    if ((type != weight_type::Q4K && type != weight_type::Q6K) ||
        in_dim % quant_group_size != 0) {
        const int rows = matmul_row_block(in_dim);

        auto *ws = static_cast<float *>(
            arena.alloc(static_cast<std::size_t>(rows) *
                        static_cast<std::size_t>(in_dim) * sizeof(float)));

        if (type == weight_type::F16) {
            auto *xr = static_cast<float *>(
                arena.alloc(static_cast<std::size_t>(seq) *
                            static_cast<std::size_t>(in_dim) * sizeof(float)));

            const std::size_t count = static_cast<std::size_t>(seq) *
                                      static_cast<std::size_t>(in_dim);

            // The cooperative fp16 GEMM multiplies fp16 activations, so
            // rounding here is what keeps this path bit-identical to it.
            for (std::size_t i = 0; i < count; ++i) {
                xr[i] = fp16_to_fp32(fp32_to_fp16(x[i]));
            }

            x = xr;
        }

        for (int o0 = 0; o0 < out_dim; o0 += rows) {
            const int rc = rows < out_dim - o0 ? rows : out_dim - o0;

            if (weight_dequant_rows(
                    weights, type, static_cast<std::uint64_t>(in_dim),
                    row_window{
                        .row_begin = static_cast<std::uint64_t>(o0),
                        .row_count = static_cast<std::uint64_t>(rc),
                    },
                    ws) != 0) {
                return -1;
            }

            matmul_rows(
                gemm_inputs{.x = x, .w = ws},
                gemm_shape{.seq = seq, .in_dim = in_dim, .row_count = rc},
                out + o0, out_dim);
        }

        return 0;
    }

    const int rows = matmul_row_block(in_dim);

    auto *ws = static_cast<float *>(
        arena.alloc(static_cast<std::size_t>(rows) *
                    static_cast<std::size_t>(in_dim) * sizeof(float)));

    auto *xf = static_cast<float *>(
        arena.alloc(static_cast<std::size_t>(seq) *
                    static_cast<std::size_t>(in_dim) * sizeof(float)));

    const std::size_t xcount =
        static_cast<std::size_t>(seq) * static_cast<std::size_t>(in_dim);

    // Both operands enter the cooperative fp16 GEMM rounded, so both round.
    for (std::size_t i = 0; i < xcount; ++i) {
        xf[i] = fp16_to_fp32(fp32_to_fp16(x[i]));
    }

    for (int o0 = 0; o0 < out_dim; o0 += rows) {
        const int rc = rows < out_dim - o0 ? rows : out_dim - o0;

        if (weight_dequant_rows(weights, type,
                                static_cast<std::uint64_t>(in_dim),
                                row_window{
                                    .row_begin = static_cast<std::uint64_t>(o0),
                                    .row_count = static_cast<std::uint64_t>(rc),
                                },
                                ws) != 0) {
            return -1;
        }

        const std::size_t wcount =
            static_cast<std::size_t>(rc) * static_cast<std::size_t>(in_dim);

        for (std::size_t i = 0; i < wcount; ++i) {
            ws[i] = fp16_to_fp32(fp32_to_fp16(ws[i]));
        }

        matmul_rows(gemm_inputs{.x = xf, .w = ws},
                    gemm_shape{.seq = seq, .in_dim = in_dim, .row_count = rc},
                    out + o0, out_dim);
    }

    return 0;
}

int linear_f32(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim, float *out, arena &arena) {
    if (!matmul_args_valid(x, weights, out, type, seq, in_dim, out_dim)) {
        return -1;
    }

    const int rows = matmul_row_block(in_dim);

    auto *ws = static_cast<float *>(
        arena.alloc(static_cast<std::size_t>(rows) *
                    static_cast<std::size_t>(in_dim) * sizeof(float)));

    for (int o0 = 0; o0 < out_dim; o0 += rows) {
        const int rc = rows < out_dim - o0 ? rows : out_dim - o0;

        if (weight_dequant_rows(weights, type,
                                static_cast<std::uint64_t>(in_dim),
                                row_window{
                                    .row_begin = static_cast<std::uint64_t>(o0),
                                    .row_count = static_cast<std::uint64_t>(rc),
                                },
                                ws) != 0) {
            return -1;
        }

        matmul_rows(gemm_inputs{.x = x, .w = ws},
                    gemm_shape{.seq = seq, .in_dim = in_dim, .row_count = rc},
                    out + o0, out_dim);
    }

    return 0;
}
} // namespace manotete::inference::ops
