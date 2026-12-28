#ifndef MANOTETE_GAME_NET_WIRE_WRITER_H
#define MANOTETE_GAME_NET_WIRE_WRITER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/net/protocol_core.h"

namespace manotete::game::net {
/// Writes bounded text or a framed resource header into a fixed wire buffer.
class wire_writer {
  public:
    explicit wire_writer(std::span<char> field);
    wire_writer(char *field, std::size_t capacity);
    explicit wire_writer(std::span<std::uint8_t> buffer);
    wire_writer(std::uint8_t *buffer, std::size_t capacity);
    ~wire_writer();
    wire_writer(wire_writer &&) noexcept;
    wire_writer &operator=(wire_writer &&) noexcept;
    wire_writer(const wire_writer &) = delete;
    wire_writer &operator=(const wire_writer &) = delete;

    /// Stores `text` in the bounded field, always leaving a terminating NUL and
    /// cutting a multi-byte code point rather than leaving a dangling lead
    /// byte.
    void copy(std::string_view text);

    /// Frames one chunk inside the bound byte buffer and reports where its
    /// payload lies; the caller writes the payload right after the header.
    resource_part_span frame_part(engine::core::const_byte_span hash,
                                  const resource_chunk_header &part);

    /// Copies a borrowed digest into an owned hash field.
    static void store_hash(engine::core::const_byte_span hash,
                           std::array<std::uint8_t, hash_size> &out);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::net

#endif // MANOTETE_GAME_NET_WIRE_WRITER_H
