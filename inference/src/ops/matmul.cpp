#include "manotete/inference/ops/matmul.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <ranges>
#include <span>

#include "manotete/inference/ops/quant.h"
#include "manotete/inference/ops/tensor_state.h"

namespace manotete::inference::ops {
std::uint32_t matmul_tile_rows(weight_type type, std::uint32_t out_dim) {
    return type == weight_type::Q4K && out_dim >= 1024U ? 32U : 8U;
}

std::uint32_t matmul_wave_rows(weight_type type, std::uint32_t out_dim) {
    return matmul_tile_rows(type, out_dim) / 8U;
}

std::uint32_t matmul_groups(weight_type type, std::uint32_t out_dim) {
    const std::uint32_t rows = matmul_tile_rows(type, out_dim);
    return (out_dim + rows - 1U) / rows;
}

std::uint32_t matmul_seq_tile(weight_type type, std::uint32_t out_dim,
                              std::uint32_t rows) {
    const bool quantized = type == weight_type::Q4K || type == weight_type::Q6K;
    return quantized && out_dim >= 1024U && rows > 1U ? 4U : 1U;
}

std::uint32_t matmul_seq_groups(weight_type type, std::uint32_t out_dim,
                                std::uint32_t rows) {
    const std::uint32_t tile = matmul_seq_tile(type, out_dim, rows);
    return (rows + tile - 1U) / tile;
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
    std::span<const float> x;
    std::span<const float> w;
};

struct gemm_shape {
    int seq;
    int in_dim;
    int row_count;
};

void matmul_rows(gemm_inputs src, gemm_shape shape, std::span<float> out,
                 int out_stride) {
    const auto in_dim = static_cast<std::size_t>(shape.in_dim);
    const auto stride = static_cast<std::size_t>(out_stride);

    int r = 0;

    for (; r + 4 <= shape.row_count; r += 4) {
        const std::size_t row = static_cast<std::size_t>(r) * in_dim;

        const std::span<const float> w0 = src.w.subspan(row, in_dim);
        const std::span<const float> w1 = src.w.subspan(row + in_dim, in_dim);

        const std::span<const float> w2 =
            src.w.subspan(row + (2U * in_dim), in_dim);

        const std::span<const float> w3 =
            src.w.subspan(row + (3U * in_dim), in_dim);

        for (int s = 0; s < shape.seq; ++s) {
            const std::span<const float> xs =
                src.x.subspan(static_cast<std::size_t>(s) * in_dim, in_dim);

            float a0 = 0.0F;
            float a1 = 0.0F;
            float a2 = 0.0F;
            float a3 = 0.0F;

            auto w0c = w0.begin();
            auto w1c = w1.begin();
            auto w2c = w2.begin();
            auto w3c = w3.begin();

            for (const float xv : xs) {
                a0 += xv * *w0c++;
                a1 += xv * *w1c++;
                a2 += xv * *w2c++;
                a3 += xv * *w3c++;
            }

            const std::size_t base = (static_cast<std::size_t>(s) * stride) +
                                     static_cast<std::size_t>(r);

            std::ranges::copy(std::array{a0, a1, a2, a3},
                              out.subspan(base, 4).begin());
        }
    }

    for (; r < shape.row_count; ++r) {
        const std::span<const float> wr =
            src.w.subspan(static_cast<std::size_t>(r) * in_dim, in_dim);

        for (int s = 0; s < shape.seq; ++s) {
            const std::span<const float> xs =
                src.x.subspan(static_cast<std::size_t>(s) * in_dim, in_dim);

            float a = 0.0F;
            auto wc = wr.begin();

            for (const float xv : xs) {
                a += xv * *wc++;
            }

            out.subspan((static_cast<std::size_t>(s) * stride) +
                            static_cast<std::size_t>(r),
                        1)
                .front() = a;
        }
    }
}

int matmul_nearest_int(float value) {
    float rounded = value + 12582912.0F;

    const std::uint32_t low =
        std::bit_cast<std::uint32_t>(rounded) & UINT32_C(0x007fffff);

    return static_cast<int>(low) - 0x00400000;
}

void matmul_quantize_q8_k(std::span<const float> x, q8_k_block &y) {
    float max = 0.0F;
    float amax = 0.0F;

    for (const float value : x) {
        const float ax = fabsf(value);

        if (ax > amax) {
            amax = ax;
            max = value;
        }
    }

    if (amax == 0.0F) {
        y.d = 0.0F;
        std::ranges::fill(y.qs, std::int8_t{0});
        std::ranges::fill(y.bsums, std::int16_t{0});
        return;
    }

    const float iscale = -127.0F / max;
    const std::span<std::int8_t> qs{y.qs};
    auto qc = qs.begin();

    for (const float value : x) {
        const int q = matmul_nearest_int(iscale * value);
        *qc++ = static_cast<std::int8_t>(q < 127 ? q : 127);
    }

    for (std::size_t j = 0; j != y.bsums.size(); ++j) {
        int sum = 0;

        for (const std::int8_t value :
             std::span<const std::int8_t>{y.qs}.subspan(j * 16U, 16U)) {
            sum += value;
        }

        y.bsums.at(j) = static_cast<std::int16_t>(sum);
    }

    y.d = 1.0F / iscale;
}

struct dot_targets {
    float *acc;
    float *acc_min;
};

void matmul_dot_q4_k(std::span<const std::uint8_t> block, const q8_k_block &x,
                     dot_targets target) {
    q4_k_block w{};
    std::memcpy(&w, block.data(), sizeof(w));
    int isum = 0;
    int mins = 0;

    for (int s = 0; s < quant_group_size / 32; ++s) {
        std::uint8_t sc = 0;
        std::uint8_t m = 0;

        quant_scale_min_k4(s, w.scales.data(),
                           k4_scale_pair{.scale = &sc, .min = &m});

        const std::size_t half = static_cast<std::size_t>(s) >> 1U;
        constexpr std::size_t lane = 32U;

        const std::span<const std::uint8_t> chunk =
            std::span<const std::uint8_t>{w.qs}.subspan(half * lane, lane);

        auto xc = std::span<const std::int8_t>{x.qs}
                      .subspan(static_cast<std::size_t>(s) * lane, lane)
                      .begin();

        int dot = 0;

        for (const std::uint8_t raw : chunk) {
            const auto byte = static_cast<std::uint32_t>(raw);

            const int qv = static_cast<int>(
                (static_cast<std::uint32_t>(s) & 1U) != 0U ? (byte >> 4U)
                                                           : (byte & 0x0FU));

            dot += qv * static_cast<int>(*xc++);
        }

        const std::size_t bs = static_cast<std::size_t>(s) * 2U;

        isum += static_cast<int>(sc) * dot;
        mins += static_cast<int>(m) * (x.bsums.at(bs) + x.bsums.at(bs + 1U));
    }

    const float d = x.d * fp16_to_fp32(w.d);
    const float dmin = -x.d * fp16_to_fp32(w.dmin);
    *target.acc += d * static_cast<float>(isum);
    *target.acc_min += dmin * static_cast<float>(mins);
}

void matmul_dot_q6_k(std::span<const std::uint8_t> block, const q8_k_block &x,
                     float *acc) {
    q6_k_block w{};
    std::memcpy(&w, block.data(), sizeof(w));
    std::int64_t isum = 0;
    std::int64_t sclsum = 0;

    for (int s = 0; s < quant_group_size / 16; ++s) {
        const int chunk = s / 8;
        const int base = (s * 16) - (chunk * 128);
        int dot = 0;

        for (int j = 0; j < 16; ++j) {
            const int r = base + j;
            const auto r32 = static_cast<std::uint32_t>(r);

            const std::uint8_t ql =
                w.ql.at((64 * chunk) + (r < 64 ? r : r - 64));

            const std::uint8_t qh = w.qh.at((32 * chunk) + (r32 & 31U));
            const auto lo6 = static_cast<std::uint32_t>(ql);
            const auto hi6 = static_cast<std::uint32_t>(qh);

            const std::uint32_t u6 = (r < 64 ? (lo6 & 0x0FU) : (lo6 >> 4U)) |
                                     (((hi6 >> (2U * (r32 >> 5U))) & 3U) << 4U);

            dot += static_cast<int>(u6) * x.qs.at((s * 16) + j);
        }

        const std::int8_t sc = w.scales.at(s);

        isum += static_cast<std::int64_t>(sc) * dot;
        sclsum += static_cast<std::int64_t>(sc) * x.bsums.at(s);
    }

    const float d = x.d * fp16_to_fp32(w.d);
    *acc += d * static_cast<float>(isum - (32 * sclsum));
}

struct linear_shape {
    int seq;
    int in_dim;
    int out_dim;
};

int linear_quant(std::span<const float> x, const void *weights,
                 weight_type type, linear_shape shape, std::span<float> out,
                 arena &arena) {
    const int nb = shape.in_dim / quant_group_size;
    const auto groups = static_cast<std::size_t>(nb);
    const auto in = static_cast<std::size_t>(shape.in_dim);

    const std::span<q8_k_block> xb{
        static_cast<q8_k_block *>(arena.alloc(
            static_cast<std::size_t>(shape.seq) * groups * sizeof(q8_k_block))),
        static_cast<std::size_t>(shape.seq) * groups};

    for (int s = 0; s < shape.seq; ++s) {
        for (int b = 0; b < nb; ++b) {
            matmul_quantize_q8_k(
                x.subspan((static_cast<std::size_t>(s) * in) +
                              (static_cast<std::size_t>(b) * quant_group_size),
                          quant_group_size),
                xb.subspan((static_cast<std::size_t>(s) * groups) +
                               static_cast<std::size_t>(b),
                           1)
                    .front());
        }
    }

    const std::size_t block_bytes = matmul_block_bytes(type);

    const std::span<const std::uint8_t> bytes{
        static_cast<const std::uint8_t *>(weights),
        static_cast<std::size_t>(shape.out_dim) * groups * block_bytes};

    for (int s = 0; s < shape.seq; ++s) {
        const std::span<float> os =
            out.subspan(static_cast<std::size_t>(s) *
                            static_cast<std::size_t>(shape.out_dim),
                        static_cast<std::size_t>(shape.out_dim));

        const std::span<const q8_k_block> xs =
            xb.subspan(static_cast<std::size_t>(s) * groups, groups);

        for (int o = 0; o < shape.out_dim; ++o) {
            const std::span<const std::uint8_t> wb = bytes.subspan(
                static_cast<std::size_t>(o) * groups * block_bytes);

            float acc = 0.0F;
            float acc_min = 0.0F;

            for (int b = 0; b < nb; ++b) {
                const std::span<const std::uint8_t> block = wb.subspan(
                    static_cast<std::size_t>(b) * block_bytes, block_bytes);

                const q8_k_block &xg =
                    xs.subspan(static_cast<std::size_t>(b), 1).front();

                if (type == weight_type::Q4K) {
                    matmul_dot_q4_k(block, xg,
                                    dot_targets{
                                        .acc = &acc,
                                        .acc_min = &acc_min,
                                    });
                } else {
                    matmul_dot_q6_k(block, xg, &acc);
                }
            }

            os.subspan(static_cast<std::size_t>(o), 1).front() = acc + acc_min;
        }
    }

    return 0;
}

std::span<const float> round_fp16(std::span<const float> source,
                                  std::span<float> destination) {
    std::ranges::transform(source, destination.begin(), [](float value) {
        return fp16_to_fp32(fp32_to_fp16(value));
    });

    return destination;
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
    const auto count = static_cast<std::size_t>(end - start);

    switch (type) {
    case weight_type::F32: {
        const std::span<const float> source{
            std::next(static_cast<const float *>(weights),
                      static_cast<std::ptrdiff_t>(start)),
            count};

        std::memcpy(dst, source.data(), count * sizeof(float));

        return 0;
    }

    case weight_type::F16: {
        const std::span<const std::uint16_t> source{
            std::next(static_cast<const std::uint16_t *>(weights),
                      static_cast<std::ptrdiff_t>(start)),
            count};

        std::ranges::transform(source, dst, [](std::uint16_t value) {
            return fp16_to_fp32(value);
        });

        return 0;
    }
    case weight_type::Q4K:
    case weight_type::Q6K: {
        const std::size_t block_bytes = matmul_block_bytes(type);
        const std::uint64_t first_block = start / quant_group_size;
        const std::uint64_t last_block = (end - 1) / quant_group_size;
        const auto *const blocks = static_cast<const std::uint8_t *>(weights);
        std::array<float, quant_group_size> tmp{};

        for (std::uint64_t b = first_block; b <= last_block; ++b) {
            const auto *const cursor =
                std::next(blocks, static_cast<std::ptrdiff_t>(b * block_bytes));

            if (type == weight_type::Q4K) {
                dequantize_q4_k(cursor, quant_group_size, tmp.data());
            } else {
                dequantize_q6_k(cursor, quant_group_size, tmp.data());
            }

            const std::uint64_t block_begin = b * quant_group_size;
            const std::uint64_t block_end = block_begin + quant_group_size;
            const std::uint64_t lo = block_begin < start ? start : block_begin;
            const std::uint64_t hi = block_end < end ? block_end : end;

            std::ranges::copy(
                std::span<const float>{tmp}.subspan(
                    static_cast<std::size_t>(lo - block_begin),
                    static_cast<std::size_t>(hi - lo)),
                std::next(dst, static_cast<std::ptrdiff_t>(lo - start)));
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
            std::span<const float>{x, static_cast<std::size_t>(seq) *
                                          static_cast<std::size_t>(in_dim)},
            weights, type,
            linear_shape{.seq = seq, .in_dim = in_dim, .out_dim = out_dim},
            std::span<float>{out, static_cast<std::size_t>(seq) *
                                      static_cast<std::size_t>(out_dim)},
            arena);
    }

    return linear_f16(x, weights, type, seq, in_dim, out_dim, out, arena);
}

int linear_f16(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim, float *out, arena &arena) {
    if (!matmul_args_valid(x, weights, out, type, seq, in_dim, out_dim)) {
        return -1;
    }

    const auto in = static_cast<std::size_t>(in_dim);
    const int rows = matmul_row_block(in_dim);

    const std::span<float> ws{
        static_cast<float *>(
            arena.alloc(static_cast<std::size_t>(rows) * in * sizeof(float))),
        static_cast<std::size_t>(rows) * in};

    const std::span<float> out_view{out, static_cast<std::size_t>(seq) *
                                             static_cast<std::size_t>(out_dim)};

    std::span<const float> x_view{x, static_cast<std::size_t>(seq) * in};

    if ((type != weight_type::Q4K && type != weight_type::Q6K) ||
        in_dim % quant_group_size != 0) {
        if (type == weight_type::F16) {
            const std::span<float> xr{
                static_cast<float *>(arena.alloc(static_cast<std::size_t>(seq) *
                                                 in * sizeof(float))),
                static_cast<std::size_t>(seq) * in};

            // The cooperative fp16 GEMM multiplies fp16 activations, so
            // rounding here is what keeps this path bit-identical to it.
            x_view = round_fp16(x_view, xr);
        }

        for (int o0 = 0; o0 < out_dim; o0 += rows) {
            const int rc = rows < out_dim - o0 ? rows : out_dim - o0;

            if (weight_dequant_rows(
                    weights, type, static_cast<std::uint64_t>(in_dim),
                    row_window{
                        .row_begin = static_cast<std::uint64_t>(o0),
                        .row_count = static_cast<std::uint64_t>(rc),
                    },
                    ws.data()) != 0) {
                return -1;
            }

            matmul_rows(
                gemm_inputs{
                    .x = x_view,
                    .w = ws.subspan(0, static_cast<std::size_t>(rc) * in),
                },
                gemm_shape{
                    .seq = seq,
                    .in_dim = in_dim,
                    .row_count = rc,
                },
                out_view.subspan(static_cast<std::size_t>(o0)), out_dim);
        }

        return 0;
    }

    const std::span<float> xf{
        static_cast<float *>(
            arena.alloc(static_cast<std::size_t>(seq) * in * sizeof(float))),
        static_cast<std::size_t>(seq) * in};

    // Both operands enter the cooperative fp16 GEMM rounded, so both round.
    const std::span<const float> xr = round_fp16(x_view, xf);

    for (int o0 = 0; o0 < out_dim; o0 += rows) {
        const int rc = rows < out_dim - o0 ? rows : out_dim - o0;

        if (weight_dequant_rows(weights, type,
                                static_cast<std::uint64_t>(in_dim),
                                row_window{
                                    .row_begin = static_cast<std::uint64_t>(o0),
                                    .row_count = static_cast<std::uint64_t>(rc),
                                },
                                ws.data()) != 0) {
            return -1;
        }

        const std::span<float> wr =
            ws.subspan(0, static_cast<std::size_t>(rc) * in);

        round_fp16(wr, wr);

        matmul_rows(gemm_inputs{.x = xr, .w = wr},
                    gemm_shape{.seq = seq, .in_dim = in_dim, .row_count = rc},
                    out_view.subspan(static_cast<std::size_t>(o0)), out_dim);
    }

    return 0;
}

int linear_f32(const float *x, const void *weights, weight_type type, int seq,
               int in_dim, int out_dim, float *out, arena &arena) {
    if (!matmul_args_valid(x, weights, out, type, seq, in_dim, out_dim)) {
        return -1;
    }

    const auto in = static_cast<std::size_t>(in_dim);
    const int rows = matmul_row_block(in_dim);

    const std::span<float> ws{
        static_cast<float *>(
            arena.alloc(static_cast<std::size_t>(rows) * in * sizeof(float))),
        static_cast<std::size_t>(rows) * in};

    const std::span<const float> x_view{x, static_cast<std::size_t>(seq) * in};

    const std::span<float> out_view{out, static_cast<std::size_t>(seq) *
                                             static_cast<std::size_t>(out_dim)};

    for (int o0 = 0; o0 < out_dim; o0 += rows) {
        const int rc = rows < out_dim - o0 ? rows : out_dim - o0;

        if (weight_dequant_rows(weights, type,
                                static_cast<std::uint64_t>(in_dim),
                                row_window{
                                    .row_begin = static_cast<std::uint64_t>(o0),
                                    .row_count = static_cast<std::uint64_t>(rc),
                                },
                                ws.data()) != 0) {
            return -1;
        }

        matmul_rows(
            gemm_inputs{
                .x = x_view,
                .w = ws.subspan(0, static_cast<std::size_t>(rc) * in),
            },
            gemm_shape{
                .seq = seq,
                .in_dim = in_dim,
                .row_count = rc,
            },
            out_view.subspan(static_cast<std::size_t>(o0)), out_dim);
    }

    return 0;
}
} // namespace manotete::inference::ops
