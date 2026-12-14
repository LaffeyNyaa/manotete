#ifndef MANOTETE_ENGINE_CORE_BYTES_H
#define MANOTETE_ENGINE_CORE_BYTES_H

#include <cstddef>
#include <cstdint>

namespace manotete::engine::core {
/** Little-endian field codecs for the archive, cache and package formats, so
    every writer and reader of a format agrees on the byte order. */

void put_u16_le(std::uint8_t *out, std::uint16_t value);

void put_u32_le(std::uint8_t *out, std::uint32_t value);

void put_u64_le(std::uint8_t *out, std::uint64_t value);

std::uint16_t get_u16_le(const std::uint8_t *in);

std::uint32_t get_u32_le(const std::uint8_t *in);

std::uint64_t get_u64_le(const std::uint8_t *in);
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_BYTES_H
