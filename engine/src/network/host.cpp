#include "manotete/engine/network/host.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include <enet/enet.h>

namespace manotete::engine::network {
namespace {
/// The fixed prefix of every packet: the message type a receiver dispatches on
/// and the payload length that follows it on the wire.
struct message_header {
    std::uint32_t type = 0;
    std::uint32_t size = 0;
};

constexpr std::uint32_t max_packet_payload = 4U * 1024U * 1024U;
constexpr std::size_t channel_count = 2;

/// ENet derives its reliable window from the bandwidth given to
/// enet_host_create and never allows more than 64 KiB, which is far below what
/// a content sync needs. The window is therefore raised through the peer
/// struct, ENet's only writable path for it.
constexpr std::uint32_t reliable_window_bytes = 1024U * 1024U;

/// ENet's own buffers hold 256 KiB, so a frame's worth of raised-window bulk
/// data overflows them and is silently dropped until a retransmission timeout
/// fires; the sockets must hold a whole frame burst.
constexpr std::uint32_t socket_buffer_bytes = 4U * 1024U * 1024U;

/// A frozen packet throttle keeps ENet's RTT-based congestion control from
/// collapsing the window to a single fragment: the game services the hosts
/// once per frame, so ACK timing looks uneven against the best round trip of
/// the epoch and the throttle would otherwise reach zero within a second.
constexpr std::uint32_t throttle_interval_ms = 5000;
} // namespace

struct host::impl {
    /// @return The process-wide enet initialization, shared by every host.
    class enet_library {
      public:
        static enet_library &instance();

        /// @throws std::runtime_error when enet cannot be initialized.
        void acquire();

        void release();

      private:
        // count is the enet_initialize/enet_deinitialize pairing state: only
        // acquire() and release() move it.
        int count_ = 0;
    };

    struct packet_free {
        void operator()(ENetPacket *packet) const {
            enet_packet_destroy(packet);
        }
    };

    static void enlarge_socket_buffers(ENetHost *host);

    /// Applies the bulk-transfer tuning to one connected peer. ENet resets the
    /// window on its 1 s bandwidth-limit epoch, so every poll repeats it
    /// instead of configuring once.
    static void tune_peer(ENetPeer *peer);

    static void tune_peers(ENetHost *host);

    /// Resolves a game peer id to its live ENet peer. Every send, queue probe
    /// and disconnect pays for this walk, and a busy room calls it a hundred
    /// times a frame, so the last answer is remembered per id; a recording only
    /// counts while the peer still answers to that id, which is also what makes
    /// a pointer to a peer that died fail the check instead of reaching a
    /// stranger.
    static ENetPeer *
    find_peer(ENetHost *enet_host,
              std::unordered_map<std::uint32_t, ENetPeer *> &cache,
              std::uint32_t peer_id);

    /// ENet's intrusive list keeps the command's list node as the first member,
    /// so the walk recovers the owner from the node pointer through its C ABI.
    static ENetOutgoingCommand *command_at(ENetListIterator iterator);

    static std::size_t queued_command_bytes(ENetList &commands,
                                            std::size_t cap);

    static void handle_receive(const event_fn &on_event, ENetPeer *peer,
                               ENetPacket *packet);

    static void handle_connect(const event_fn &on_event,
                               std::uint32_t &next_peer_id, ENetPeer *peer,
                               bool is_server, bool &connected);

    static void handle_disconnect(const event_fn &on_event, ENetPeer *peer,
                                  bool is_server, bool &connected);

    ENetHost *host = nullptr;
    ENetPeer *client_peer = nullptr;

    /// Last ENet peer found per game id; emptied whenever the host services or
    /// flushes, when a disconnect is asked for, and when a fresh host takes
    /// over, so a recording never outlives the peer it named.
    std::unordered_map<std::uint32_t, ENetPeer *> peer_cache;

    bool is_server = false;
    bool connected = false;
    std::uint32_t next_peer_id = 0;
};

host::impl::enet_library &host::impl::enet_library::instance() {
    static enet_library library;
    return library;
}

void host::impl::enet_library::acquire() {
    if (count_ == 0 && enet_initialize() != 0) {
        throw std::runtime_error("failed to initialize enet");
    }

    ++count_;
}

void host::impl::enet_library::release() {
    --count_;

    if (count_ == 0) {
        enet_deinitialize();
    }
}

void host::impl::enlarge_socket_buffers(ENetHost *enet_host) {
    if (enet_host == nullptr) {
        return;
    }

    static_cast<void>(
        enet_socket_set_option(enet_host->socket, ENET_SOCKOPT_SNDBUF,
                               static_cast<int>(socket_buffer_bytes)));

    static_cast<void>(
        enet_socket_set_option(enet_host->socket, ENET_SOCKOPT_RCVBUF,
                               static_cast<int>(socket_buffer_bytes)));
}

void host::impl::tune_peer(ENetPeer *peer) {
    if (peer == nullptr || peer->state != ENET_PEER_STATE_CONNECTED) {
        return;
    }

    peer->windowSize = reliable_window_bytes;
}

void host::impl::tune_peers(ENetHost *enet_host) {
    if (enet_host == nullptr) {
        return;
    }

    const std::span<ENetPeer> peers(enet_host->peers, enet_host->peerCount);

    std::ranges::for_each(peers,
                          [](ENetPeer &peer) { host::impl::tune_peer(&peer); });
}

ENetPeer *
host::impl::find_peer(ENetHost *enet_host,
                      std::unordered_map<std::uint32_t, ENetPeer *> &cache,
                      std::uint32_t peer_id) {
    if (enet_host == nullptr || peer_id == 0) {
        return nullptr;
    }

    const auto live = [peer_id](const ENetPeer &peer) {
        if (peer.state == ENET_PEER_STATE_DISCONNECTED ||
            peer.state == ENET_PEER_STATE_ZOMBIE) {
            return false;
        }

        return peer.data != nullptr &&
               static_cast<std::uint32_t>(
                   std::bit_cast<std::uintptr_t>(peer.data)) == peer_id;
    };

    const auto recorded = cache.find(peer_id);

    if (recorded != cache.end()) {
        if (live(*recorded->second)) {
            return recorded->second;
        }

        cache.erase(recorded);
    }

    const std::span<ENetPeer> peers(enet_host->peers, enet_host->peerCount);

    const auto matched = std::ranges::find_if(peers, live);

    if (matched == std::ranges::end(peers)) {
        return nullptr;
    }

    cache.insert_or_assign(peer_id, &*matched);
    return &*matched;
}

ENetOutgoingCommand *host::impl::command_at(ENetListIterator iterator) {
    // NOLINTNEXTLINE(bugprone-bitwise-pointer-cast)
    return std::bit_cast<ENetOutgoingCommand *>(iterator);
}

std::size_t host::impl::queued_command_bytes(ENetList &commands,
                                             std::size_t cap) {
    std::size_t total = 0;

    for (ENetListIterator iterator = enet_list_begin(&commands);
         iterator != enet_list_end(&commands);
         iterator = enet_list_next(iterator)) {
        total += host::impl::command_at(iterator)->fragmentLength;

        if (total >= cap) {
            return total;
        }
    }

    return total;
}

void host::impl::handle_receive(const event_fn &on_event, ENetPeer *peer,
                                ENetPacket *packet) {
    const auto peer_id =
        static_cast<std::uint32_t>(std::bit_cast<std::uintptr_t>(peer->data));

    const std::span bytes{static_cast<const std::uint8_t *>(packet->data),
                          packet->dataLength};

    if (bytes.size() < sizeof(message_header)) {
        return;
    }

    message_header header;
    std::memcpy(&header, bytes.data(), sizeof(header));

    if (header.size > max_packet_payload ||
        static_cast<std::size_t>(header.size) > bytes.size() - sizeof(header)) {
        return;
    }

    const std::span payload = bytes.subspan(sizeof(header));

    if (on_event) {
        on_event(event_kind::Receive, peer_id, header.type, payload.data(),
                 header.size);
    }
}

void host::impl::handle_connect(const event_fn &on_event,
                                std::uint32_t &next_peer_id, ENetPeer *peer,
                                bool is_server, bool &connected) {
    if (is_server) {
        ++next_peer_id;

        if (next_peer_id == 0) {
            ++next_peer_id;
        }

        peer->data =
            std::bit_cast<void *>(static_cast<std::uintptr_t>(next_peer_id));
    } else {
        connected = true;
    }

    const auto peer_id =
        static_cast<std::uint32_t>(std::bit_cast<std::uintptr_t>(peer->data));

    enet_peer_throttle_configure(peer, throttle_interval_ms, 0, 0);
    host::impl::tune_peer(peer);

    if (on_event) {
        on_event(event_kind::Connected, peer_id, 0, nullptr, 0);
    }
}

void host::impl::handle_disconnect(const event_fn &on_event, ENetPeer *peer,
                                   bool is_server, bool &connected) {
    const auto peer_id =
        static_cast<std::uint32_t>(std::bit_cast<std::uintptr_t>(peer->data));

    const bool failed = !is_server && !connected;

    if (!is_server) {
        connected = false;
    }

    peer->data = nullptr;

    if (on_event) {
        on_event(failed ? event_kind::ConnectFailed : event_kind::Disconnected,
                 peer_id, 0, nullptr, 0);
    }
}

host::host() : impl_(std::make_unique<impl>()) {
    impl::enet_library::instance().acquire();
}

host::~host() {
    if (impl_->host != nullptr) {
        enet_host_destroy(impl_->host);
    }

    impl::enet_library::instance().release();
}

bool host::listen(listen_limits limits) {
    if (impl_->host != nullptr || limits.max_clients == 0) {
        return false;
    }

    ENetAddress address;
    address.host = ENET_HOST_ANY;
    address.port = limits.port;

    impl_->host = enet_host_create(&address, limits.max_clients + 2U,
                                   channel_count, 0, 0);

    if (impl_->host == nullptr) {
        return false;
    }

    impl::enlarge_socket_buffers(impl_->host);

    impl_->is_server = true;
    impl_->connected = true;

    impl_->peer_cache.clear();
    return true;
}

bool host::connect(const std::string &remote_address, std::uint16_t port) {
    if (impl_->host != nullptr || remote_address.empty() || port == 0) {
        return false;
    }

    ENetAddress address;
    address.port = port;

    if (enet_address_set_host(&address, remote_address.c_str()) != 0) {
        return false;
    }

    impl_->host = enet_host_create(nullptr, 1, channel_count, 0, 0);

    if (impl_->host == nullptr) {
        return false;
    }

    impl::enlarge_socket_buffers(impl_->host);

    impl_->client_peer =
        enet_host_connect(impl_->host, &address, channel_count, 0);

    if (impl_->client_peer == nullptr) {
        enet_host_destroy(impl_->host);
        impl_->host = nullptr;
        return false;
    }

    impl_->client_peer->data =
        std::bit_cast<void *>(static_cast<std::uintptr_t>(1U));

    impl_->is_server = false;
    impl_->connected = false;

    impl_->peer_cache.clear();
    return true;
}

void host::poll(const event_fn &on_event) {
    if (impl_->host == nullptr) {
        return;
    }

    for (;;) {
        ENetEvent event;
        const int result = enet_host_service(impl_->host, &event, 0);

        if (result <= 0) {
            break;
        }

        switch (event.type) {
        case ENET_EVENT_TYPE_CONNECT:
            impl::handle_connect(on_event, impl_->next_peer_id, event.peer,
                                 impl_->is_server, impl_->connected);

            break;

        case ENET_EVENT_TYPE_DISCONNECT:
            impl::handle_disconnect(on_event, event.peer, impl_->is_server,
                                    impl_->connected);

            break;

        case ENET_EVENT_TYPE_RECEIVE: {
            const std::unique_ptr<ENetPacket, impl::packet_free> received(
                event.packet);

            impl::handle_receive(on_event, event.peer, received.get());

            break;
        }

        default:
            break;
        }

        if (impl_->host == nullptr) {
            return;
        }
    }

    impl::tune_peers(impl_->host);
    enet_host_flush(impl_->host);
    impl_->peer_cache.clear();
}

void host::flush() {
    if (impl_->host != nullptr) {
        impl::tune_peers(impl_->host);
        enet_host_flush(impl_->host);
        impl_->peer_cache.clear();
    }
}

bool host::send(message_target target, const void *data, std::size_t size,
                std::uint32_t channel) {
    if (impl_->host == nullptr || size > max_packet_payload ||
        (size > 0 && data == nullptr) || channel >= channel_count) {
        return false;
    }

    ENetPeer *peer =
        impl::find_peer(impl_->host, impl_->peer_cache, target.peer);

    if (peer == nullptr) {
        return false;
    }

    const std::size_t total = sizeof(message_header) + size;

    ENetPacket *packet =
        enet_packet_create(nullptr, total, ENET_PACKET_FLAG_RELIABLE);

    if (packet == nullptr) {
        return false;
    }

    message_header header;
    header.type = target.type;
    header.size = static_cast<std::uint32_t>(size);
    std::memcpy(packet->data, &header, sizeof(header));

    const std::span packet_bytes{static_cast<std::uint8_t *>(packet->data),
                                 total};

    if (size > 0) {
        std::memcpy(packet_bytes.subspan(sizeof(header)).data(), data, size);
    }

    if (enet_peer_send(peer, static_cast<enet_uint8>(channel), packet) != 0) {
        enet_packet_destroy(packet);
        return false;
    }

    return true;
}

std::size_t host::queued_bytes(queue_probe probe) const {
    if (impl_->host == nullptr) {
        return 0;
    }

    ENetPeer *target =
        impl::find_peer(impl_->host, impl_->peer_cache, probe.peer);

    if (target == nullptr) {
        return 0;
    }

    const std::size_t cap = probe.cap;

    auto total = static_cast<std::size_t>(target->reliableDataInTransit);

    if (total >= cap) {
        return total;
    }

    total += impl::queued_command_bytes(target->outgoingSendReliableCommands,
                                        cap - total);

    if (total >= cap) {
        return total;
    }

    return total +
           impl::queued_command_bytes(target->outgoingCommands, cap - total);
}

void host::disconnect(std::uint32_t peer) {
    if (impl_->host == nullptr) {
        return;
    }

    ENetPeer *target = impl::find_peer(impl_->host, impl_->peer_cache, peer);

    if (target != nullptr) {
        enet_peer_disconnect(target, 0);
        enet_host_flush(impl_->host);
    }

    impl_->peer_cache.clear();
}

void host::disconnect_all() {
    if (impl_->host == nullptr) {
        return;
    }

    const std::span<ENetPeer> peers(impl_->host->peers, impl_->host->peerCount);

    std::ranges::for_each(peers, [](ENetPeer &peer) {
        if (peer.state == ENET_PEER_STATE_CONNECTED) {
            enet_peer_disconnect(&peer, 0);
        }
    });

    enet_host_flush(impl_->host);
    impl_->peer_cache.clear();
}

bool host::peer_is_local(std::uint32_t peer) const {
    if (impl_->host == nullptr) {
        return false;
    }

    const ENetPeer *target =
        impl::find_peer(impl_->host, impl_->peer_cache, peer);

    if (target == nullptr) {
        return false;
    }

    // The address is read as a number, not as text: a textual prefix test both
    // depends on ENet's formatter and lets a name such as "127.evil" pass.
    // These hosts are built IPv4-only, so the 32-bit field is the whole story;
    // IPv6 loopback never reaches this code because no such host is created.
    const std::uint32_t address = ENET_NET_TO_HOST_32(target->address.host);

    return (address >> 24U) == 127U;
}
} // namespace manotete::engine::network
