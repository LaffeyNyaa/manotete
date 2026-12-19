#ifndef MANOTETE_ENGINE_NETWORK_HOST_H
#define MANOTETE_ENGINE_NETWORK_HOST_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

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

/// Reliable UDP networking between the lobby server and clients. Peers are
/// tuned for the room's bulk resource sync: ENet's window is raised and its
/// RTT-driven throttle frozen, and the socket buffers are enlarged, because
/// the game services the hosts once per frame and the default 64 KiB window
/// would otherwise cap file transfers at a few MB/s.
class host {
  public:
    /// Throws std::runtime_error when enet cannot be initialized.
    host();

    ~host();
    host(const host &) = delete;
    host &operator=(const host &) = delete;
    host(host &&) = delete;
    host &operator=(host &&) = delete;

    /// Starts a server; returns false on failure.
    bool listen(listen_limits limits);

    /// Starts connecting to a server; returns false on failure.
    bool connect(const std::string &remote_address, std::uint16_t port);

    /// Services the host and forwards events to the callback.
    void poll(const event_fn &on_event);

    /// Sends queued packets and keeps the connection alive.
    void flush();

    /// Sends a message on a channel; false when the peer is unknown, the
    /// payload is too large, or the channel does not exist.
    bool send(message_target target, const void *data, std::size_t size,
              std::uint32_t channel);

    /// Bytes this peer still holds in its outgoing queues, including reliable
    /// data already sent but not yet acknowledged. A bulk sender uses it to
    /// stop queueing faster than the peer drains, because ENet's window only
    /// bounds data in flight, not the queued commands behind it. The walk stops
    /// as soon as `cap` passes: a sender deciding "over my window or not" must
    /// not enumerate a multi-megabyte backlog every frame, and a memory report
    /// is the only caller that wants the exact sum.
    [[nodiscard]] std::size_t queued_bytes(queue_probe probe) const;

    void disconnect(std::uint32_t peer);

    /// Whether that peer connected from a loopback address, which is the local
    /// client of a server this machine also runs.
    [[nodiscard]] bool peer_is_local(std::uint32_t peer) const;

    /// Gracefully tells every connected peer this host is leaving, so remote
    /// servers drop it at once.
    void disconnect_all();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::network

#endif // MANOTETE_ENGINE_NETWORK_HOST_H
