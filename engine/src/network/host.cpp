#include "mano/engine/network/host.h"

#include <cstring>
#include <stdexcept>
#include <string_view>

#include <enet/enet.h>

namespace mano::engine::network {

namespace {

constexpr std::uint32_t max_packet_payload = 4u * 1024u * 1024u;
constexpr std::size_t channel_count = 2;

struct message_header {
    std::uint32_t type;
    std::uint32_t size;
};

/** Pairs enet initialization and deinitialization through a reference count. */
class enet_library {
  public:
    void acquire() {
        if (count_ == 0 && enet_initialize() != 0) {
            throw std::runtime_error("failed to initialize enet");
        }

        ++count_;
    }

    void release() {
        --count_;

        if (count_ == 0) {
            enet_deinitialize();
        }
    }

  private:
    int count_ = 0;
};

enet_library &library() {
    static enet_library instance;
    return instance;
}

} // namespace

struct host::impl {
    ENetHost *host = nullptr;
    ENetPeer *client_peer = nullptr;
    bool is_server = false;
    bool connected = false;
    std::uint32_t next_peer_id = 0;
};

host::host() : impl_(std::make_unique<impl>()) { library().acquire(); }

host::~host() {
    if (impl_->host != nullptr) {
        enet_host_destroy(impl_->host);
    }

    library().release();
}

bool host::listen(std::uint16_t port, std::size_t max_clients) {
    if (impl_->host != nullptr || max_clients == 0) {
        return false;
    }

    ENetAddress address;
    address.host = ENET_HOST_ANY;
    address.port = port;

    impl_->host =
        enet_host_create(&address, max_clients + 2u, channel_count, 0, 0);

    if (impl_->host == nullptr) {
        return false;
    }

    impl_->is_server = true;
    impl_->connected = true;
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

    impl_->client_peer =
        enet_host_connect(impl_->host, &address, channel_count, 0);

    if (impl_->client_peer == nullptr) {
        enet_host_destroy(impl_->host);
        impl_->host = nullptr;
        return false;
    }

    impl_->client_peer->data =
        reinterpret_cast<void *>(static_cast<std::uintptr_t>(1u));

    impl_->is_server = false;
    impl_->connected = false;
    return true;
}

namespace {

ENetPeer *find_peer(ENetHost *enet_host, std::uint32_t peer_id) {
    if (enet_host == nullptr || peer_id == 0) {
        return nullptr;
    }

    for (std::size_t index = 0; index < enet_host->peerCount; ++index) {
        ENetPeer *peer = &enet_host->peers[index];

        if (peer->state == ENET_PEER_STATE_DISCONNECTED ||
            peer->state == ENET_PEER_STATE_ZOMBIE) {
            continue;
        }

        if (peer->data != nullptr &&
            static_cast<std::uint32_t>(
                reinterpret_cast<std::uintptr_t>(peer->data)) == peer_id) {
            return peer;
        }
    }

    return nullptr;
}

void handle_receive(const event_fn &on_event, ENetPeer *peer,
                    ENetPacket *packet) {
    const std::uint32_t peer_id = static_cast<std::uint32_t>(
        reinterpret_cast<std::uintptr_t>(peer->data));

    if (packet->dataLength < sizeof(message_header)) {
        return;
    }

    message_header header;
    std::memcpy(&header, packet->data, sizeof(header));

    if (header.size > max_packet_payload ||
        static_cast<std::size_t>(header.size) >
            packet->dataLength - sizeof(header)) {
        return;
    }

    const std::uint8_t *payload =
        static_cast<const std::uint8_t *>(packet->data) + sizeof(header);

    if (on_event) {
        on_event(event_kind::Receive, peer_id, header.type, payload,
                 header.size);
    }
}

} // namespace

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

        if (impl_->host == nullptr) {
            return;
        }

        switch (event.type) {
        case ENET_EVENT_TYPE_CONNECT: {
            if (impl_->is_server) {
                ++impl_->next_peer_id;

                if (impl_->next_peer_id == 0) {
                    ++impl_->next_peer_id;
                }

                event.peer->data = reinterpret_cast<void *>(
                    static_cast<std::uintptr_t>(impl_->next_peer_id));
            } else {
                impl_->connected = true;
            }

            const std::uint32_t peer_id = static_cast<std::uint32_t>(
                reinterpret_cast<std::uintptr_t>(event.peer->data));

            if (on_event) {
                on_event(event_kind::Connected, peer_id, 0, nullptr, 0);
            }

            if (impl_->host == nullptr) {
                return;
            }

            break;
        }

        case ENET_EVENT_TYPE_DISCONNECT: {
            const std::uint32_t peer_id = static_cast<std::uint32_t>(
                reinterpret_cast<std::uintptr_t>(event.peer->data));

            const bool failed = !impl_->is_server && !impl_->connected;

            if (!impl_->is_server) {
                impl_->connected = false;
            }

            event.peer->data = nullptr;

            if (on_event) {
                on_event(failed ? event_kind::ConnectFailed
                                : event_kind::Disconnected,
                         peer_id, 0, nullptr, 0);
            }

            if (impl_->host == nullptr) {
                return;
            }

            break;
        }
        case ENET_EVENT_TYPE_RECEIVE:
            handle_receive(on_event, event.peer, event.packet);
            enet_packet_destroy(event.packet);

            if (impl_->host == nullptr) {
                return;
            }

            break;
        default:
            break;
        }
    }

    enet_host_flush(impl_->host);
}

void host::flush() {
    if (impl_->host != nullptr) {
        enet_host_flush(impl_->host);
    }
}

bool host::send(std::uint32_t peer, std::uint32_t type, const void *data,
                std::size_t size, std::uint32_t channel) {
    if (impl_->host == nullptr || size > max_packet_payload ||
        (size > 0 && data == nullptr) || channel >= channel_count) {
        return false;
    }

    ENetPeer *target = find_peer(impl_->host, peer);

    if (target == nullptr) {
        return false;
    }

    const std::size_t total = sizeof(message_header) + size;

    ENetPacket *packet =
        enet_packet_create(nullptr, total, ENET_PACKET_FLAG_RELIABLE);

    if (packet == nullptr) {
        return false;
    }

    message_header header;
    header.type = type;
    header.size = static_cast<std::uint32_t>(size);
    std::memcpy(packet->data, &header, sizeof(header));

    if (size > 0) {
        std::memcpy(static_cast<std::uint8_t *>(packet->data) + sizeof(header),
                    data, size);
    }

    if (enet_peer_send(target, static_cast<enet_uint8>(channel), packet) != 0) {
        enet_packet_destroy(packet);
        return false;
    }

    return true;
}

void host::disconnect(std::uint32_t peer) {
    if (impl_->host == nullptr) {
        return;
    }

    ENetPeer *target = find_peer(impl_->host, peer);

    if (target != nullptr) {
        enet_peer_disconnect(target, 0);
        enet_host_flush(impl_->host);
    }
}

void host::disconnect_all() {
    if (impl_->host == nullptr) {
        return;
    }

    for (std::size_t index = 0; index < impl_->host->peerCount; ++index) {
        ENetPeer *peer = &impl_->host->peers[index];

        if (peer->state == ENET_PEER_STATE_CONNECTED) {
            enet_peer_disconnect(peer, 0);
        }
    }

    enet_host_flush(impl_->host);
}

bool host::peer_is_local(std::uint32_t peer) const {
    if (impl_->host == nullptr) {
        return false;
    }

    const ENetPeer *target = find_peer(impl_->host, peer);

    if (target == nullptr) {
        return false;
    }

    char text[64] = {};

    if (enet_address_get_host_ip(&target->address, text, sizeof(text)) != 0) {
        return false;
    }

    const std::string_view host_text{text};

    return host_text.rfind("127.", 0) == 0 || host_text == "::1" ||
           host_text.rfind("::ffff:127.", 0) == 0;
}

} // namespace mano::engine::network
