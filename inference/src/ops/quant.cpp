#include "manotete/inference/ops/quant.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iterator>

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
    const std::uint32_t w = static_cast<std::uint32_t>(value) << 16U;
    const std::uint32_t sign = w & UINT32_C(0x80000000);
    const std::uint32_t two_w = w + w;

    const std::uint32_t exp_offset = UINT32_C(0xE0) << 23U;
    const float exp_scale = quant_fp32_from_bits(UINT32_C(0x7800000));

    const float normalized_value =
        quant_fp32_from_bits((two_w >> 4U) + exp_offset) * exp_scale;

    const std::uint32_t magic_mask = UINT32_C(126) << 23U;
    const float magic_bias = 0.5F;

    const float denormalized_value =
        quant_fp32_from_bits((two_w >> 17U) | magic_mask) - magic_bias;

    const std::uint32_t denormalized_cutoff = UINT32_C(1) << 27U;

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

    base = quant_fp32_from_bits((bias >> 1U) + UINT32_C(0x07800000)) + base;
    const std::uint32_t bits = quant_fp32_to_bits(base);
    const std::uint32_t exp_bits = (bits >> 13U) & UINT32_C(0x00007C00);
    const std::uint32_t mantissa_bits = bits & UINT32_C(0x00000FFF);
    const std::uint32_t nonsign = exp_bits + mantissa_bits;

    return static_cast<std::uint16_t>(
        (sign >> 16U) |
        (shl1_w > UINT32_C(0xFF000000) ? UINT16_C(0x7E00) : nonsign));
}

void quant_scale_min_k4(int index, const std::uint8_t *scales,
                        const k4_scale_pair &out) {
    const auto offset = static_cast<std::ptrdiff_t>(index);

    if (index < 4) {
        *out.scale =
            static_cast<std::uint8_t>(*std::next(scales, offset) & 63U);

        *out.min =
            static_cast<std::uint8_t>(*std::next(scales, offset + 4) & 63U);
    } else {
        const auto cur = static_cast<std::uint32_t>(*std::next(scales, offset));

        const auto prev =
            static_cast<std::uint32_t>(*std::next(scales, offset - 4));

        const auto next =
            static_cast<std::uint32_t>(*std::next(scales, offset + 4));

        *out.scale =
            static_cast<std::uint8_t>((next & 0xFU) | ((prev >> 6U) << 4U));

        *out.min =
            static_cast<std::uint8_t>((next >> 4U) | ((cur >> 6U) << 4U));
    }
}
} // namespace manotete::inference::ops
