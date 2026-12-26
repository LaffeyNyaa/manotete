#ifndef MANOTETE_ENGINE_NETWORK_HOST_H
#define MANOTETE_ENGINE_NETWORK_HOST_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "manotete/engine/network/host_types.h"

namespace manotete::engine::network {
/// Reliable UDP networking between the lobby server and clients. Peers are
/// tuned for the room's bulk resource sync: ENet's window is raised and its
/// RTT-driven throttle frozen, and the socket buffers are enlarged, because
/// the game services the hosts once per frame and the default 64 KiB window
/// would otherwise cap file transfers at a few MB/s.
class host {
  public:
    /// @throws std::runtime_error when enet cannot be initialized.
    host();

    ~host();
    host(const host &) = delete;
    host &operator=(const host &) = delete;
    host(host &&) = delete;
    host &operator=(host &&) = delete;

    /// Starts a server; returns false on failure.
    /// @return False when the server cannot bind.
    bool listen(listen_limits limits);

    /// Starts connecting to a server; returns false on failure.
    /// @return False when the connection cannot be started.
    bool connect(const std::string &remote_address, std::uint16_t port);

    void poll(const event_fn &on_event);

    /// Sends queued packets and keeps the connection alive.
    void flush();

    /// @param channel ENet channel id.
    /// @return False for an unknown peer, oversized payload, or missing
    /// channel.
    bool send(message_target target, const void *data, std::size_t size,
              std::uint32_t channel);

    /// Bytes this peer still holds in its outgoing queues, including reliable
    /// data already sent but not yet acknowledged. A bulk sender uses it to
    /// stop queueing faster than the peer drains, because ENet's window only
    /// bounds data in flight, not the queued commands behind it.
    /// @param cap Stop counting once the backlog passes this many bytes.
    /// @return Bytes queued for `probe`, up to `cap`.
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
