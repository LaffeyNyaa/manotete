#include "manotete/game/net/wire_writer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "manotete/engine/core/bytes.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/protocol_resource.h"
#include "manotete/game/text/utf8.h"

namespace manotete::game::net {
struct wire_writer::impl {
    std::span<std::byte> buffer;
    explicit impl(std::span<std::byte> output) : buffer(output) {}
};

wire_writer::wire_writer(std::span<char> field)
    : impl_(std::make_unique<impl>(std::as_writable_bytes(field))) {}

wire_writer::wire_writer(char *field, std::size_t capacity)
    : wire_writer(std::span<char>{field, capacity}) {}

wire_writer::wire_writer(std::span<std::uint8_t> buffer)
    : impl_(std::make_unique<impl>(std::as_writable_bytes(buffer))) {}

wire_writer::wire_writer(std::uint8_t *buffer, std::size_t capacity)
    : wire_writer(std::span<std::uint8_t>{buffer, capacity}) {}

wire_writer::~wire_writer() = default;

wire_writer::wire_writer(wire_writer &&) noexcept = default;

wire_writer &wire_writer::operator=(wire_writer &&) noexcept = default;

void wire_writer::copy(std::string_view text) {
    const std::size_t capacity = impl_->buffer.size();

    if (capacity == 0) {
        return;
    }

    // Cutting a multi-byte sequence in half leaves a dangling lead byte in a
    // field every receiver later counts code points in, bakes glyphs from and
    // formats locale templates into, so a truncation keeps only the code
    // points that fit whole.
    const std::size_t length = text::utf8_prefix_length(text, capacity - 1);
    std::string bounded{text.substr(0, length)};
    bounded.push_back('\0');
    std::memcpy(impl_->buffer.data(), bounded.data(), bounded.size());
}

resource_part_span wire_writer::frame_part(engine::core::const_byte_span hash,
                                           const resource_chunk_header &part) {
    const std::uint32_t offset =
        part.chunk_index * static_cast<std::uint32_t>(chunk_size);

    const std::uint32_t bytes = std::min<std::uint32_t>(
        static_cast<std::uint32_t>(chunk_size), part.total_size - offset);

    message_resource_part header{};
    std::memcpy(header.hash.data(), hash.data(), hash_size);
    header.chunk_index = part.chunk_index;
    header.chunk_count = part.chunk_count;
    header.total_size = part.total_size;
    header.bytes = static_cast<std::uint16_t>(bytes);
    std::memcpy(impl_->buffer.data(), &header, sizeof(header));

    return resource_part_span{.offset = offset, .bytes = bytes};
}

void wire_writer::store_hash(engine::core::const_byte_span hash,
                             std::array<std::uint8_t, hash_size> &out) {
    std::memcpy(out.data(), hash.data(), std::min(hash.size(), out.size()));
}
} // namespace manotete::game::net
