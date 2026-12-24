#include "manotete/game/net/server_packet_io.h"

namespace manotete::game::net {
struct server_packet_io::impl {
    /// The scratch buffer every streamed download chunk is framed in, kept for
    /// the room like the voice buffer instead of a fresh sixteen-kilobyte stack
    /// array per pass.
    std::vector<std::uint8_t> download_buffer;

    /// The buffer every room snapshot is encoded into: the broadcast runs at
    /// the merge cadence, so one growing vector serves the whole serving life
    /// instead of allocating a packet per frame.
    std::vector<std::uint8_t> room_packet;

    /// The scratch packet every catalog batch is encoded into, reused instead
    /// of building a fresh vector for each peer and each published row.
    std::vector<std::uint8_t> catalog_packet;

    /// The rows one catalog batch is assembled in before encoding, kept on the
    /// room so sending a catalog needs no per-call batch allocation.
    std::array<message_catalog_entry, catalog_batch_limit> catalog_batch{};

    /// The scratch packet a role's history restore is encoded into; the send
    /// copies the bytes before it returns, so one buffer serves every restore.
    std::vector<std::uint8_t> history_buffer;

    /// The standing presences rebuilt in place for the shared standing rules;
    /// joining and leaving run on every move and command, so the room reuses
    /// one vector instead of allocating a room list per call.
    std::vector<message_player> standing_buffer;
};

server_packet_io::server_packet_io() : impl_(std::make_unique<impl>()) {}

server_packet_io::~server_packet_io() = default;

std::vector<std::uint8_t> &server_packet_io::download_buffer() {
    return impl_->download_buffer;
}

const std::vector<std::uint8_t> &server_packet_io::download_buffer() const {
    return impl_->download_buffer;
}

std::vector<std::uint8_t> &server_packet_io::room_packet() {
    return impl_->room_packet;
}

const std::vector<std::uint8_t> &server_packet_io::room_packet() const {
    return impl_->room_packet;
}

std::vector<std::uint8_t> &server_packet_io::catalog_packet() {
    return impl_->catalog_packet;
}

const std::vector<std::uint8_t> &server_packet_io::catalog_packet() const {
    return impl_->catalog_packet;
}

std::array<message_catalog_entry, catalog_batch_limit> &
server_packet_io::catalog_batch() {
    return impl_->catalog_batch;
}

const std::array<message_catalog_entry, catalog_batch_limit> &
server_packet_io::catalog_batch() const {
    return impl_->catalog_batch;
}

std::vector<std::uint8_t> &server_packet_io::history_buffer() {
    return impl_->history_buffer;
}

const std::vector<std::uint8_t> &server_packet_io::history_buffer() const {
    return impl_->history_buffer;
}

std::vector<message_player> &server_packet_io::standing_buffer() {
    return impl_->standing_buffer;
}

const std::vector<message_player> &server_packet_io::standing_buffer() const {
    return impl_->standing_buffer;
}
} // namespace manotete::game::net
