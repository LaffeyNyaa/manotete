#include "manotete/inference/ops/quant.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "manotete/inference/ops/tensor_state.h"

// The half precision conversion reproduces the bit twiddling of the reference
// stack, so the widened values match the GPU backend to the last bit.
static float quant_fp32_from_bits(uint32_t bits) {
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static uint32_t quant_fp32_to_bits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

float mano_quant_fp16_to_fp32(uint16_t value) {
    const uint32_t w = (uint32_t)value << 16U;
    const uint32_t sign = w & UINT32_C(0x80000000);
    const uint32_t two_w = w + w;

    const uint32_t exp_offset = UINT32_C(0xE0) << 23U;
    const float exp_scale = quant_fp32_from_bits(UINT32_C(0x7800000));

    const float normalized_value =
        quant_fp32_from_bits((two_w >> 4U) + exp_offset) * exp_scale;

    const uint32_t magic_mask = UINT32_C(126) << 23U;
    const float magic_bias = 0.5F;

    const float denormalized_value =
        quant_fp32_from_bits((two_w >> 17U) | magic_mask) - magic_bias;

    const uint32_t denormalized_cutoff = UINT32_C(1) << 27U;

    const uint32_t result = sign | (two_w < denormalized_cutoff
                                        ? quant_fp32_to_bits(denormalized_value)
                                        : quant_fp32_to_bits(normalized_value));

    return quant_fp32_from_bits(result);
}

uint16_t mano_quant_fp32_to_fp16(float value) {
    const float scale_to_inf = quant_fp32_from_bits(UINT32_C(0x77800000));
    const float scale_to_zero = quant_fp32_from_bits(UINT32_C(0x08800000));
    float base = (fabsf(value) * scale_to_inf) * scale_to_zero;
    const uint32_t w = quant_fp32_to_bits(value);
    const uint32_t shl1_w = w + w;
    const uint32_t sign = w & UINT32_C(0x80000000);
    uint32_t bias = shl1_w & UINT32_C(0xFF000000);

    bias = bias > UINT32_C(0x71000000) ? bias : UINT32_C(0x71000000);

    base = quant_fp32_from_bits((bias >> 1U) + UINT32_C(0x07800000)) + base;
    const uint32_t bits = quant_fp32_to_bits(base);
    const uint32_t exp_bits = (bits >> 13U) & UINT32_C(0x00007C00);
    const uint32_t mantissa_bits = bits & UINT32_C(0x00000FFF);
    const uint32_t nonsign = exp_bits + mantissa_bits;

    return (
        uint16_t)((sign >> 16U) |
                  (shl1_w > UINT32_C(0xFF000000) ? UINT16_C(0x7E00) : nonsign));
}

void mano_quant_scale_min_k4(int index, const unsigned char *scales,
                             mano_k4_scale_pair_t out) {
    if (index < 4) {
        *out.scale = (unsigned char)(scales[index] & 63U);
        *out.min = (unsigned char)(scales[index + 4] & 63U);
        return;
    }

    const uint32_t cur = (uint32_t)scales[index];
    const uint32_t prev = (uint32_t)scales[index - 4];
    const uint32_t next = (uint32_t)scales[index + 4];

    *out.scale = (unsigned char)((next & 0xFU) | ((prev >> 6U) << 4U));
    *out.min = (unsigned char)((next >> 4U) | ((cur >> 6U) << 4U));
}
