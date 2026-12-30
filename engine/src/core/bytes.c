#include "manotete/engine/core/bytes.h"

#include <stddef.h>

uint16_t mano_bytes_get_u16_le(const uint8_t *in) {
    return (uint16_t)((uint16_t)in[0] | ((uint16_t)in[1] << 8U));
}

uint32_t mano_bytes_get_u32_le(const uint8_t *in) {
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8U) |
           ((uint32_t)in[2] << 16U) | ((uint32_t)in[3] << 24U);
}

uint64_t mano_bytes_get_u64_le(const uint8_t *in) {
    uint64_t value = 0U;

    for (size_t index = 0U; index < 8U; ++index) {
        value |= ((uint64_t)in[index]) << (index * 8U);
    }

    return value;
}

void mano_bytes_put_u16_le(uint8_t *out, uint16_t value) {
    out[0] = (uint8_t)(value & 0xFFU);
    out[1] = (uint8_t)((value >> 8U) & 0xFFU);
}

void mano_bytes_put_u32_le(uint8_t *out, uint32_t value) {
    out[0] = (uint8_t)(value & 0xFFU);
    out[1] = (uint8_t)((value >> 8U) & 0xFFU);
    out[2] = (uint8_t)((value >> 16U) & 0xFFU);
    out[3] = (uint8_t)((value >> 24U) & 0xFFU);
}

void mano_bytes_put_u64_le(uint8_t *out, uint64_t value) {
    for (size_t index = 0U; index < 8U; ++index) {
        out[index] = (uint8_t)((value >> (index * 8U)) & 0xFFU);
    }
}
