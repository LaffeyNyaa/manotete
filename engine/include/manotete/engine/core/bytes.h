#ifndef MANOTETE_ENGINE_CORE_BYTES_H
#define MANOTETE_ENGINE_CORE_BYTES_H

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace manotete::engine::core {
/// Little-endian field codecs for the archive, cache and package formats, so
/// every writer and reader of a format agrees on the byte order.

void put_u16_le(std::uint8_t *out, std::uint16_t value);

void put_u32_le(std::uint8_t *out, std::uint32_t value);

void put_u64_le(std::uint8_t *out, std::uint64_t value);

std::uint16_t get_u16_le(const std::uint8_t *in);

std::uint32_t get_u32_le(const std::uint8_t *in);

std::uint64_t get_u64_le(const std::uint8_t *in);

/// A borrowed byte buffer of any length, so a producer and a consumer of raw
/// bytes share one view type instead of a pointer-and-count pair. Owned
/// fixed-length values such as digests and color components stay
/// `std::array`; these aliases name only what the callee neither owns nor
/// sizes at compile time.
using byte_span = std::span<std::byte>;

/// The read-only view of a borrowed byte buffer; see `byte_span`.
using const_byte_span = std::span<const std::byte>;

/// The same buffer read as characters, for the interfaces that carry borrowed
/// bytes through a `std::string_view`: the wire field helpers and the archive
/// readers. Borrows, never copies, so the caller keeps owning the storage.
std::string_view bytes_text(const_byte_span bytes);
} // namespace manotete::engine::core

#endif // MANOTETE_ENGINE_CORE_BYTES_H
