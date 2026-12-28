#include "manotete/game/net/server_packet_io.h"

namespace manotete::game::net {
struct server_packet_io::impl {
    std::vector<std::uint8_t> download_buffer;

    std::vector<std::uint8_t> room_packet;

    std::vector<std::uint8_t> catalog_packet;

    std::array<message_catalog_entry, catalog_batch_limit> catalog_batch{};

    std::vector<std::uint8_t> history_buffer;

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
