#include "manotete/game/net/server_peers.h"

namespace manotete::game::net {
struct server_peers::impl {
    std::vector<server_peer> peers;

    /// The last time the log reported why a peer is still held outside.
    std::uint64_t accept_log_ticks = 0;

    std::uint64_t ping_ticks = 0;
};

server_peers::server_peers() : impl_(std::make_unique<impl>()) {}

server_peers::~server_peers() = default;

std::vector<server_peer> &server_peers::peers() { return impl_->peers; }

const std::vector<server_peer> &server_peers::peers() const {
    return impl_->peers;
}

std::uint64_t &server_peers::accept_log_ticks() {
    return impl_->accept_log_ticks;
}

const std::uint64_t &server_peers::accept_log_ticks() const {
    return impl_->accept_log_ticks;
}

std::uint64_t &server_peers::ping_ticks() { return impl_->ping_ticks; }

const std::uint64_t &server_peers::ping_ticks() const {
    return impl_->ping_ticks;
}
} // namespace manotete::game::net
