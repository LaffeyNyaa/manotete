#ifndef MANO_ENGINE_CORE_BYTES_H
#define MANO_ENGINE_CORE_BYTES_H

#include <stdint.h>

/// @return The little-endian 16-bit word at `in`.
uint16_t mano_bytes_get_u16_le(const uint8_t *in);

/// @return The little-endian 32-bit word at `in`.
uint32_t mano_bytes_get_u32_le(const uint8_t *in);

/// @return The little-endian 64-bit word at `in`.
uint64_t mano_bytes_get_u64_le(const uint8_t *in);

/// Stores `value` little-endian at `out`.
void mano_bytes_put_u16_le(uint8_t *out, uint16_t value);

/// Stores `value` little-endian at `out`.
void mano_bytes_put_u32_le(uint8_t *out, uint32_t value);

/// Stores `value` little-endian at `out`.
void mano_bytes_put_u64_le(uint8_t *out, uint64_t value);

#endif // MANO_ENGINE_CORE_BYTES_H
