#include "mano/inference/ops/quant.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "mano/inference/ops/tensor_state.h"

namespace {

float quant_fp32_from_bits(std::uint32_t bits) {
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

std::uint32_t quant_fp32_to_bits(float value) {
    std::uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

} // namespace

namespace mano::inference::ops {

float fp16_to_fp32(std::uint16_t value) {
    const std::uint32_t w = static_cast<std::uint32_t>(value) << 16;
    const std::uint32_t sign = w & UINT32_C(0x80000000);
    const std::uint32_t two_w = w + w;

    const std::uint32_t exp_offset = UINT32_C(0xE0) << 23;
    const float exp_scale = quant_fp32_from_bits(UINT32_C(0x7800000));

    const float normalized_value =
        quant_fp32_from_bits((two_w >> 4) + exp_offset) * exp_scale;

    const std::uint32_t magic_mask = UINT32_C(126) << 23;
    const float magic_bias = 0.5f;

    const float denormalized_value =
        quant_fp32_from_bits((two_w >> 17) | magic_mask) - magic_bias;

    const std::uint32_t denormalized_cutoff = UINT32_C(1) << 27;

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

    if (bias < UINT32_C(0x71000000)) {
        bias = UINT32_C(0x71000000);
    }

    base = quant_fp32_from_bits((bias >> 1) + UINT32_C(0x07800000)) + base;
    const std::uint32_t bits = quant_fp32_to_bits(base);
    const std::uint32_t exp_bits = (bits >> 13) & UINT32_C(0x00007C00);
    const std::uint32_t mantissa_bits = bits & UINT32_C(0x00000FFF);
    const std::uint32_t nonsign = exp_bits + mantissa_bits;

    return static_cast<std::uint16_t>(
        (sign >> 16) |
        (shl1_w > UINT32_C(0xFF000000) ? UINT16_C(0x7E00) : nonsign));
}

void quant_scale_min_k4(int index, const std::uint8_t *q, std::uint8_t *d,
                        std::uint8_t *m) {
    if (index < 4) {
        *d = static_cast<std::uint8_t>(q[index] & 63);
        *m = static_cast<std::uint8_t>(q[index + 4] & 63);
    } else {
        *d = static_cast<std::uint8_t>((q[index + 4] & 0xF) |
                                       ((q[index - 4] >> 6) << 4));

        *m = static_cast<std::uint8_t>((q[index + 4] >> 4) | (q[index] >> 6)
                                                                 << 4);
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
        memcpy(out, data,
               static_cast<std::size_t>(element_count) * sizeof(float));
    }

    return 0;
}

int dequantize_f16(const void *data, std::uint64_t element_count, float *out) {
    if (data == nullptr || out == nullptr) {
        return -1;
    }

    const std::uint8_t *src = static_cast<const std::uint8_t *>(data);

    for (std::uint64_t i = 0; i < element_count; ++i) {
        std::uint16_t bits = 0;
        std::memcpy(&bits, src + i * sizeof(std::uint16_t), sizeof(bits));
        out[i] = fp16_to_fp32(bits);
    }

    return 0;
}

int dequantize_q4_k(const void *blocks, std::uint64_t element_count,
                    float *out) {
    if (blocks == nullptr || out == nullptr ||
        element_count % quant_group_size != 0) {
        return -1;
    }

    const std::uint8_t *src = static_cast<const std::uint8_t *>(blocks);
    const std::uint64_t nb = element_count / quant_group_size;

    for (std::uint64_t i = 0; i < nb; i++) {
        q4_k_block block{};
        std::memcpy(&block, src + i * sizeof(q4_k_block), sizeof(block));
        const std::uint8_t *q = block.qs;

        const float d = fp16_to_fp32(block.d);
        const float min = fp16_to_fp32(block.dmin);

        int is = 0;
        std::uint8_t sc;
        std::uint8_t m;

        for (int j = 0; j < quant_group_size; j += 64) {
            mano::inference::ops::quant_scale_min_k4(is + 0, block.scales, &sc,
                                                     &m);

            const float d1 = d * sc;
            const float m1 = min * m;

            mano::inference::ops::quant_scale_min_k4(is + 1, block.scales, &sc,
                                                     &m);

            const float d2 = d * sc;
            const float m2 = min * m;

            for (int l = 0; l < 32; ++l) {
                *out++ = d1 * (q[l] & 0xF) - m1;
            }

            for (int l = 0; l < 32; ++l) {
                *out++ = d2 * (q[l] >> 4) - m2;
            }

            q += 32;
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

    const std::uint8_t *src = static_cast<const std::uint8_t *>(blocks);
    const std::uint64_t nb = element_count / quant_group_size;

    for (std::uint64_t i = 0; i < nb; i++) {
        q6_k_block block{};
        std::memcpy(&block, src + i * sizeof(q6_k_block), sizeof(block));
        const float d = fp16_to_fp32(block.d);

        const std::uint8_t *ql = block.ql;
        const std::uint8_t *qh = block.qh;
        const std::int8_t *sc = block.scales;

        for (int n = 0; n < quant_group_size; n += 128) {
            for (int l = 0; l < 32; ++l) {
                int is = l / 16;

                const std::int8_t q1 =
                    static_cast<std::int8_t>((ql[l + 0] & 0xF) |
                                             (((qh[l] >> 0) & 3) << 4)) -
                    32;

                const std::int8_t q2 =
                    static_cast<std::int8_t>((ql[l + 32] & 0xF) |
                                             (((qh[l] >> 2) & 3) << 4)) -
                    32;

                const std::int8_t q3 =
                    static_cast<std::int8_t>((ql[l + 0] >> 4) |
                                             (((qh[l] >> 4) & 3) << 4)) -
                    32;

                const std::int8_t q4 =
                    static_cast<std::int8_t>((ql[l + 32] >> 4) |
                                             (((qh[l] >> 6) & 3) << 4)) -
                    32;

                out[l + 0] = d * sc[is + 0] * q1;
                out[l + 32] = d * sc[is + 2] * q2;
                out[l + 64] = d * sc[is + 4] * q3;
                out[l + 96] = d * sc[is + 6] * q4;
            }

            out += 128;
            ql += 64;
            qh += 32;
            sc += 8;
        }
    }

    return 0;
}

} // namespace mano::inference::ops
