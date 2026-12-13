#include "manotete/inference/ops/quant.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <span>

#include "manotete/inference/ops/tensor_state.h"

namespace manotete::inference::ops {
namespace {
float quant_fp32_from_bits(std::uint32_t bits) {
    return std::bit_cast<float>(bits);
}

std::uint32_t quant_fp32_to_bits(float value) {
    return std::bit_cast<std::uint32_t>(value);
}
} // namespace

float fp16_to_fp32(std::uint16_t value) {
    const std::uint32_t w = static_cast<std::uint32_t>(value) << 16u;
    const std::uint32_t sign = w & UINT32_C(0x80000000);
    const std::uint32_t two_w = w + w;

    const std::uint32_t exp_offset = UINT32_C(0xE0) << 23u;
    const float exp_scale = quant_fp32_from_bits(UINT32_C(0x7800000));

    const float normalized_value =
        quant_fp32_from_bits((two_w >> 4u) + exp_offset) * exp_scale;

    const std::uint32_t magic_mask = UINT32_C(126) << 23u;
    const float magic_bias = 0.5f;

    const float denormalized_value =
        quant_fp32_from_bits((two_w >> 17u) | magic_mask) - magic_bias;

    const std::uint32_t denormalized_cutoff = UINT32_C(1) << 27u;

    const std::uint32_t result =
        sign |
        (two_w < denormalized_cutoff ? quant_fp32_to_bits(denormalized_value)
                                     : quant_fp32_to_bits(normalized_value));

    return quant_fp32_from_bits(result);
}

std::uint16_t fp32_to_fp16(float value) {
    const float scale_to_inf = quant_fp32_from_bits(UINT32_C(0x77800000));
    const float scale_to_zero = quant_fp32_from_bits(UINT32_C(0x08800000));
    float base = (fabsf(value) * scale_to_inf) * scale_to_zero;
    const std::uint32_t w = quant_fp32_to_bits(value);
    const std::uint32_t shl1_w = w + w;
    const std::uint32_t sign = w & UINT32_C(0x80000000);
    std::uint32_t bias = shl1_w & UINT32_C(0xFF000000);

    bias = std::max(bias, UINT32_C(0x71000000));

    base = quant_fp32_from_bits((bias >> 1u) + UINT32_C(0x07800000)) + base;
    const std::uint32_t bits = quant_fp32_to_bits(base);
    const std::uint32_t exp_bits = (bits >> 13u) & UINT32_C(0x00007C00);
    const std::uint32_t mantissa_bits = bits & UINT32_C(0x00000FFF);
    const std::uint32_t nonsign = exp_bits + mantissa_bits;

    return static_cast<std::uint16_t>(
        (sign >> 16u) |
        (shl1_w > UINT32_C(0xFF000000) ? UINT16_C(0x7E00) : nonsign));
}

void quant_scale_min_k4(int index, const std::uint8_t *scales,
                        const k4_scale_pair &out) {
    const auto offset = static_cast<std::ptrdiff_t>(index);

    if (index < 4) {
        *out.scale =
            static_cast<std::uint8_t>(*std::next(scales, offset) & 63u);

        *out.min =
            static_cast<std::uint8_t>(*std::next(scales, offset + 4) & 63u);
    } else {
        const auto cur = static_cast<std::uint32_t>(*std::next(scales, offset));

        const auto prev =
            static_cast<std::uint32_t>(*std::next(scales, offset - 4));

        const auto next =
            static_cast<std::uint32_t>(*std::next(scales, offset + 4));

        *out.scale =
            static_cast<std::uint8_t>((next & 0xFu) | ((prev >> 6u) << 4u));

        *out.min =
            static_cast<std::uint8_t>((next >> 4u) | ((cur >> 6u) << 4u));
    }
}

int dequantize_f32(const void *data, std::uint64_t element_count, float *out) {
    if (data == nullptr || out == nullptr) {
        return -1;
    }

    if (element_count > UINT64_MAX / sizeof(float)) {
        return -1;
    }

    if (data != out) {
        std::memcpy(out, data,
                    static_cast<std::size_t>(element_count) * sizeof(float));
    }

    return 0;
}

int dequantize_f16(const void *data, std::uint64_t element_count, float *out) {
    if (data == nullptr || out == nullptr) {
        return -1;
    }

    const auto count = static_cast<std::size_t>(element_count);

    const std::span<const std::uint8_t> source{
        static_cast<const std::uint8_t *>(data), count * sizeof(std::uint16_t)};

    const std::span<float> result{out, count};
    auto in = source.begin();

    for (float &value : result) {
        std::uint16_t bits = 0;
        std::memcpy(&bits, &*in, sizeof(bits));
        in += 2;
        value = fp16_to_fp32(bits);
    }

    return 0;
}

int dequantize_q4_k(const void *blocks, std::uint64_t element_count,
                    float *out) {
    if (blocks == nullptr || out == nullptr ||
        element_count % quant_group_size != 0) {
        return -1;
    }

    const auto count = static_cast<std::size_t>(element_count);

    const std::span<const std::uint8_t> source{
        static_cast<const std::uint8_t *>(blocks),
        static_cast<std::size_t>(element_count / quant_group_size) *
            sizeof(q4_k_block)};

    const std::span<float> result{out, count};
    auto block_cursor = source.begin();
    auto out_cursor = result.begin();

    for (std::uint64_t i = 0; i != element_count / quant_group_size; ++i) {
        q4_k_block block{};
        std::memcpy(&block, &*block_cursor, sizeof(block));
        block_cursor += sizeof(q4_k_block);

        const std::span<const std::uint8_t> q{block.qs};

        const float d = fp16_to_fp32(block.d);
        const float min = fp16_to_fp32(block.dmin);

        int is = 0;
        std::uint8_t sc = 0;
        std::uint8_t m = 0;

        for (int j = 0; j < quant_group_size; j += 64) {
            quant_scale_min_k4(is + 0, block.scales.data(),
                               k4_scale_pair{.scale = &sc, .min = &m});

            const float d1 = d * static_cast<float>(sc);
            const float m1 = min * static_cast<float>(m);

            quant_scale_min_k4(is + 1, block.scales.data(),
                               k4_scale_pair{.scale = &sc, .min = &m});

            const float d2 = d * static_cast<float>(sc);
            const float m2 = min * static_cast<float>(m);

            const std::size_t nibbles = static_cast<std::size_t>(j / 64) * 32u;

            for (const std::uint8_t byte : q.subspan(nibbles, 32u)) {
                *out_cursor++ = (d1 * static_cast<float>(byte & 0xFu)) - m1;
            }

            for (const std::uint8_t byte : q.subspan(nibbles, 32u)) {
                *out_cursor++ = (d2 * static_cast<float>(byte >> 4u)) - m2;
            }

            is += 2;
        }
    }

    return 0;
}

int dequantize_q6_k(const void *blocks, std::uint64_t element_count,
                    float *out) {
    if (blocks == nullptr || out == nullptr ||
        element_count % quant_group_size != 0) {
        return -1;
    }

    const auto count = static_cast<std::size_t>(element_count);

    const std::span<const std::uint8_t> source{
        static_cast<const std::uint8_t *>(blocks),
        static_cast<std::size_t>(element_count / quant_group_size) *
            sizeof(q6_k_block)};

    const std::span<float> result{out, count};
    auto block_cursor = source.begin();

    for (std::uint64_t i = 0; i != element_count / quant_group_size; ++i) {
        q6_k_block block{};
        std::memcpy(&block, &*block_cursor, sizeof(block));
        block_cursor += sizeof(q6_k_block);

        const float d = fp16_to_fp32(block.d);

        const std::span<const std::uint8_t> ql{block.ql};
        const std::span<const std::uint8_t> qh{block.qh};
        const std::span<const std::int8_t> sc{block.scales};

        for (std::size_t n = 0; n != static_cast<std::size_t>(quant_group_size);
             n += 128u) {
            const std::span<const std::uint8_t> lo = ql.subspan(n / 2u, 32u);

            const std::span<const std::uint8_t> hi =
                ql.subspan((n / 2u) + 32u, 32u);

            const std::span<const std::uint8_t> nib = qh.subspan(n / 4u, 32u);
            const std::span<const std::int8_t> scales = sc.subspan(n / 16u, 8u);
            const std::span<float> o = result.subspan(n, 128u);

            auto o0 = o.begin();
            auto o1 = o.subspan(32u, 32u).begin();
            auto o2 = o.subspan(64u, 32u).begin();
            auto o3 = o.subspan(96u, 32u).begin();

            for (std::size_t l = 0; l != 32u; ++l) {
                const std::size_t is = l / 16u;

                const auto q0 =
                    static_cast<std::uint32_t>(lo.subspan(l, 1u).front());

                const auto q32 =
                    static_cast<std::uint32_t>(hi.subspan(l, 1u).front());

                const auto h =
                    static_cast<std::uint32_t>(nib.subspan(l, 1u).front());

                const std::uint32_t u1 = (q0 & 0xFu) | ((h & 3u) << 4u);

                const std::uint32_t u2 =
                    (q32 & 0xFu) | (((h >> 2u) & 3u) << 4u);

                const std::uint32_t u3 = (q0 >> 4u) | (((h >> 4u) & 3u) << 4u);

                const std::uint32_t u4 = (q32 >> 4u) | (((h >> 6u) & 3u) << 4u);

                const int q1 = static_cast<int>(u1) - 32;
                const int q2 = static_cast<int>(u2) - 32;
                const int q3 = static_cast<int>(u3) - 32;
                const int q4 = static_cast<int>(u4) - 32;

                const float c0 =
                    d * static_cast<float>(scales.subspan(is * 2u, 1u).front());

                const float c2 =
                    d * static_cast<float>(
                            scales.subspan((is * 2u) + 1u, 1u).front());

                const float c4 =
                    d * static_cast<float>(
                            scales.subspan((is * 2u) + 2u, 1u).front());

                const float c6 =
                    d * static_cast<float>(
                            scales.subspan((is * 2u) + 3u, 1u).front());

                *o0++ = c0 * static_cast<float>(q1);
                *o1++ = c2 * static_cast<float>(q2);
                *o2++ = c4 * static_cast<float>(q3);
                *o3++ = c6 * static_cast<float>(q4);
            }
        }
    }

    return 0;
}
} // namespace manotete::inference::ops
