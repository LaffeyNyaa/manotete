#pragma once

#include <cstddef>
#include <cstdint>

namespace manotete::engine::core {

/** Little-endian field codecs for the archive, cache and package formats, so
    every writer and reader of a format agrees on the byte order. */

inline void put_u16_le(std::uint8_t *out, std::uint16_t value) {
    out[0] = static_cast<std::uint8_t>(value & 0xFFu);
    out[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFu);
}

inline void put_u32_le(std::uint8_t *out, std::uint32_t value) {
    out[0] = static_cast<std::uint8_t>(value & 0xFFu);
    out[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFu);
    out[2] = static_cast<std::uint8_t>((value >> 16) & 0xFFu);
    out[3] = static_cast<std::uint8_t>((value >> 24) & 0xFFu);
}

inline void put_u64_le(std::uint8_t *out, std::uint64_t value) {
    for (std::size_t index = 0; index < 8; ++index) {
        out[index] = static_cast<std::uint8_t>((value >> (index * 8)) & 0xFFu);
    }
}

inline std::uint16_t get_u16_le(const std::uint8_t *in) {
    return static_cast<std::uint16_t>(in[0]) | static_cast<std::uint16_t>(in[1])
                                                   << 8;
}

inline std::uint32_t get_u32_le(const std::uint8_t *in) {
    return static_cast<std::uint32_t>(in[0]) |
           static_cast<std::uint32_t>(in[1]) << 8 |
           static_cast<std::uint32_t>(in[2]) << 16 |
           static_cast<std::uint32_t>(in[3]) << 24;
}

inline std::uint64_t get_u64_le(const std::uint8_t *in) {
    std::uint64_t value = 0;

    for (std::size_t index = 0; index < 8; ++index) {
        value |= static_cast<std::uint64_t>(in[index]) << (index * 8);
    }

    return value;
}

} // namespace manotete::engine::core
