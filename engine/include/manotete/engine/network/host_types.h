#ifndef MANOTETE_ENGINE_NETWORK_HOST_TYPES_H
#define MANOTETE_ENGINE_NETWORK_HOST_TYPES_H

#include <cstddef>
#include <cstdint>
#include <functional>

namespace manotete::engine::network {
/// Kinds of events reported by host::poll.
enum class event_kind : std::uint8_t {
    Connected,
    Disconnected,
    Receive,
    ConnectFailed,
};

using event_fn =
    std::function<void(event_kind kind, std::uint32_t peer, std::uint32_t type,
                       const void *data, std::size_t size)>;

/// What a server binds. Both halves are bare integers, so handed over
/// separately a swap would silently cap the room at the port number rather than
/// refuse to start.
struct listen_limits {
    std::uint16_t port;
    std::size_t max_clients;
};

/// Whom a message addresses and which message it is. Peer ids and message types
/// share one width, and a swapped pair is still a well-formed packet that no
/// peer ever recognizes.
struct message_target {
    std::uint32_t peer;
    std::uint32_t type;
};

/// Whose backlog to measure and where to stop counting. A peer id and a byte
/// cap are both plain counts, so handed over separately a swap would report the
/// number of bytes an id happens to be rather than answer the question. Both
/// are named by every caller: walking the entire backlog is a decision a bulk
/// sender must not inherit, so an unbounded default would hide the one call
/// that wants the exact sum.
struct queue_probe {
    std::uint32_t peer;
    std::size_t cap;
};
} // namespace manotete::engine::network

#endif // MANOTETE_ENGINE_NETWORK_HOST_TYPES_H
