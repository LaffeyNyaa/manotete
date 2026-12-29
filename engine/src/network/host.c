#include "manotete/engine/network/host.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <enet/enet.h>

#include "manotete/engine/core/bytes.h"

// Every reliable message carries an 8-byte envelope: the message type and then
// the payload length, both little-endian 32-bit words. Reading the length first
// lets a receiver drop a truncated or oversized message before it decodes a
// byte of the payload.
static const size_t MESSAGE_HEADER_SIZE = 8U;
static const size_t MESSAGE_TYPE_OFFSET = 0U;
static const size_t MESSAGE_LENGTH_OFFSET = 4U;

static const uint32_t MAX_PACKET_PAYLOAD = 4U * 1024U * 1024U;

// One channel for room traffic and one for bulk resource sync; ENet sends them
// independently, so a transfer never holds a chat line behind it.
static const size_t CHANNEL_COUNT = 2U;

// A room streams resources in bulk, far past ENet's 64 KiB default window.
static const uint32_t RELIABLE_WINDOW_BYTES = 1024U * 1024U;
static const uint32_t SOCKET_BUFFER_BYTES = 4U * 1024U * 1024U;

// The interval only sets how often ENet would reconsider a peer's throttle; the
// zero acceleration and deceleration below mean it never does, which keeps the
// window tuned here from being cut down to a lossy link's measured throughput.
static const uint32_t THROTTLE_INTERVAL_MS = 5000U;

struct mano_host {
    ENetHost *host;
    // One id slot per peer ENet allocated; a peer's `data` points at its own
    // slot, so the id stays a number instead of being squeezed into a pointer.
    uint32_t *peer_ids;
    bool is_server;
    bool connected;
    // Peer ids are handed out here rather than by ENet; 0 stays reserved for
    // "no id assigned", so the counter skips it on a wrap.
    uint32_t next_peer_id;
};

// ENet's initialize/deinitialize pair is process-wide, so every host shares one
// reference count behind this accessor. Hosts are created, serviced and
// destroyed from the one thread that runs poll(), so the count needs no lock,
// exactly as the original service did; a second thread creating a host would
// have to serialize itself first.
typedef struct mano_enet_library {
    int count;
} mano_enet_library_t;

static mano_enet_library_t g_enet_library;

static mano_enet_library_t *enet_library_instance(void) {
    return &g_enet_library;
}

static bool enet_library_acquire(mano_enet_library_t *library) {
    if (library->count == 0 && enet_initialize() != 0) {
        return false;
    }

    ++library->count;
    return true;
}

static void enet_library_release(mano_enet_library_t *library) {
    --library->count;

    if (library->count == 0) {
        enet_deinitialize();
    }
}

// The id a caller knows travels in ENet's own per-peer `data` field: ENet never
// touches it, it outlives a reconnection into the same slot, and a peer whose
// `data` is NULL has not been assigned one yet. ENet hands out peers from one
// array the host owns, so a peer finds its id slot by its offset in that array,
// and the id itself stays a number instead of being squeezed into a pointer.
static uint32_t peer_id_of(const ENetPeer *peer) {
    if (peer->data == NULL) {
        return 0U;
    }

    return *(const uint32_t *)peer->data;
}

static void set_peer_id(mano_host_t *host, ENetPeer *peer, uint32_t peer_id) {
    const size_t index = (size_t)(peer - host->host->peers);
    host->peer_ids[index] = peer_id;
    peer->data = &host->peer_ids[index];
}

// The slots are allocated once per ENet host, so every peer slot has somewhere
// to keep its id before ENet reports the first connection.
static bool assign_peer_ids(mano_host_t *host) {
    host->peer_ids = calloc(host->host->peerCount, sizeof(*host->peer_ids));
    return host->peer_ids != NULL;
}

// Windows quietly clamps a socket buffer to the transport's maximum and both
// platforms keep the host usable with whatever they granted, so the results
// carry no decision the caller could act on.
static void enlarge_socket_buffers(const ENetHost *enet_host) {
    if (enet_host == NULL) {
        return;
    }

    (void)enet_socket_set_option(enet_host->socket, ENET_SOCKOPT_SNDBUF,
                                 (int)SOCKET_BUFFER_BYTES);

    (void)enet_socket_set_option(enet_host->socket, ENET_SOCKOPT_RCVBUF,
                                 (int)SOCKET_BUFFER_BYTES);
}

static void tune_peer(ENetPeer *peer) {
    if (peer == NULL || peer->state != ENET_PEER_STATE_CONNECTED) {
        return;
    }

    peer->windowSize = RELIABLE_WINDOW_BYTES;
}

static void tune_peers(ENetHost *enet_host) {
    if (enet_host == NULL) {
        return;
    }

    for (size_t index = 0U; index < enet_host->peerCount; ++index) {
        tune_peer(&enet_host->peers[index]);
    }
}

static bool peer_matches(const ENetPeer *peer, uint32_t peer_id) {
    if (peer->state == ENET_PEER_STATE_DISCONNECTED ||
        peer->state == ENET_PEER_STATE_ZOMBIE) {
        return false;
    }

    if (peer->data == NULL) {
        return false;
    }

    return peer_id_of(peer) == peer_id;
}

// A scan replaces the id index the C++ service kept: ENet hands out peer slots
// from one array the host owns, that array holds at most max_clients + 2 peers,
// and a room services a few dozen, so a walk costs nothing next to the
// invalidation an index would need after every slot change.
static ENetPeer *find_peer(const ENetHost *enet_host, uint32_t peer_id) {
    if (enet_host == NULL || peer_id == 0U) {
        return NULL;
    }

    for (size_t index = 0U; index < enet_host->peerCount; ++index) {
        if (peer_matches(&enet_host->peers[index], peer_id)) {
            return &enet_host->peers[index];
        }
    }

    return NULL;
}

// A list node sits at the start of the command that owns it, so the node
// address is the command address.
static const ENetOutgoingCommand *command_at(ENetListIterator iterator) {
    return (const ENetOutgoingCommand *)iterator;
}

static size_t queued_command_bytes(const ENetList *commands, size_t cap) {
    size_t total = 0U;

    for (ENetListIterator iterator = enet_list_begin(commands);
         iterator != enet_list_end(commands);
         iterator = enet_list_next(iterator)) {
        total += command_at(iterator)->fragmentLength;

        if (total >= cap) {
            return total;
        }
    }

    return total;
}

static void handle_receive(mano_event_fn_t on_event, void *user,
                           const ENetPeer *peer, const ENetPacket *packet) {
    if (packet->dataLength < MESSAGE_HEADER_SIZE) {
        return;
    }

    const uint8_t *bytes = packet->data;

    const uint32_t type = mano_bytes_get_u32_le(bytes + MESSAGE_TYPE_OFFSET);

    const uint32_t size = mano_bytes_get_u32_le(bytes + MESSAGE_LENGTH_OFFSET);

    // A sender that lied about its own length would otherwise make the receiver
    // hand out a payload the packet never carried.
    if (size > MAX_PACKET_PAYLOAD ||
        (size_t)size > packet->dataLength - MESSAGE_HEADER_SIZE) {
        return;
    }

    if (on_event != NULL) {
        on_event(MANO_EVENT_RECEIVE, peer_id_of(peer), type,
                 bytes + MESSAGE_HEADER_SIZE, (size_t)size, user);
    }
}

static void handle_connect(mano_host_t *host, mano_event_fn_t on_event,
                           void *user, ENetPeer *peer) {
    if (host->is_server) {
        ++host->next_peer_id;

        if (host->next_peer_id == 0U) {
            ++host->next_peer_id;
        }

        set_peer_id(host, peer, host->next_peer_id);
    } else {
        host->connected = true;
    }

    enet_peer_throttle_configure(peer, THROTTLE_INTERVAL_MS, 0U, 0U);
    tune_peer(peer);

    if (on_event != NULL) {
        on_event(MANO_EVENT_CONNECTED, peer_id_of(peer), 0U, NULL, 0U, user);
    }
}

static void handle_disconnect(mano_host_t *host, mano_event_fn_t on_event,
                              void *user, ENetPeer *peer) {
    const uint32_t peer_id = peer_id_of(peer);

    // A client that never finished a connection lost it before it existed, so
    // the same ENet event reports a failed join rather than a dropped session.
    bool failed = false;

    if (!host->is_server) {
        if (!host->connected) {
            failed = true;
        }

        host->connected = false;
    }

    peer->data = NULL;

    if (on_event != NULL) {
        on_event(failed ? MANO_EVENT_CONNECT_FAILED : MANO_EVENT_DISCONNECTED,
                 peer_id, 0U, NULL, 0U, user);
    }
}

// A borrowed address is not NUL-terminated while enet_address_set_host()
// insists on a name, so the address is copied once and released before this
// returns.
static char *address_text_copy(const char *text, size_t size) {
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, text, size);
    copy[size] = '\0';

    return copy;
}

mano_host_t *mano_host_create(void) {
    mano_enet_library_t *library = enet_library_instance();

    if (!enet_library_acquire(library)) {
        return NULL;
    }

    mano_host_t *host = calloc(1U, sizeof(*host));

    if (host == NULL) {
        enet_library_release(library);
    }

    return host;
}

void mano_host_destroy(mano_host_t *host) {
    if (host == NULL) {
        return;
    }

    if (host->host != NULL) {
        enet_host_destroy(host->host);
    }

    free(host->peer_ids);
    enet_library_release(enet_library_instance());
    free(host);
}

mano_status_t mano_host_listen(mano_host_t *host, mano_listen_limits_t limits,
                               bool *listening) {
    if (host == NULL || listening == NULL) {
        return MANO_ERR_INVALID;
    }

    *listening = false;

    if (host->host != NULL || limits.max_clients == 0U) {
        return MANO_OK;
    }

    ENetAddress address;
    address.host = ENET_HOST_ANY;
    address.port = limits.port;

    // ENet keeps two peer slots of its own beyond the clients a room serves.
    host->host = enet_host_create(&address, limits.max_clients + 2U,
                                  CHANNEL_COUNT, 0U, 0U);

    if (host->host == NULL) {
        return MANO_OK;
    }

    if (!assign_peer_ids(host)) {
        enet_host_destroy(host->host);
        host->host = NULL;
        return MANO_ERR_ALLOC;
    }

    enlarge_socket_buffers(host->host);

    host->is_server = true;
    host->connected = true;
    *listening = true;

    return MANO_OK;
}

mano_status_t mano_host_connect(mano_host_t *host, const char *remote_address,
                                size_t remote_address_size, uint16_t port,
                                bool *connecting) {
    if (host == NULL || connecting == NULL || remote_address == NULL) {
        return MANO_ERR_INVALID;
    }

    *connecting = false;

    if (host->host != NULL || remote_address_size == 0U || port == 0U) {
        return MANO_OK;
    }

    // A text that long cannot name a host, and its copy would wrap.
    if (remote_address_size == SIZE_MAX) {
        return MANO_ERR_INVALID;
    }

    char *remote_text = address_text_copy(remote_address, remote_address_size);

    if (remote_text == NULL) {
        return MANO_ERR_ALLOC;
    }

    ENetAddress address;
    address.port = port;

    const int resolved = enet_address_set_host(&address, remote_text);
    free(remote_text);

    if (resolved != 0) {
        return MANO_OK;
    }

    host->host = enet_host_create(NULL, 1U, CHANNEL_COUNT, 0U, 0U);

    if (host->host == NULL) {
        return MANO_OK;
    }

    if (!assign_peer_ids(host)) {
        enet_host_destroy(host->host);
        host->host = NULL;
        return MANO_ERR_ALLOC;
    }

    enlarge_socket_buffers(host->host);

    ENetPeer *client =
        enet_host_connect(host->host, &address, CHANNEL_COUNT, 0U);

    if (client == NULL) {
        enet_host_destroy(host->host);
        host->host = NULL;
        free(host->peer_ids);
        host->peer_ids = NULL;

        return MANO_OK;
    }

    set_peer_id(host, client, 1U);
    host->is_server = false;
    host->connected = false;
    *connecting = true;

    return MANO_OK;
}

void mano_host_poll(mano_host_t *host, mano_event_fn_t on_event, void *user) {
    if (host == NULL || host->host == NULL) {
        return;
    }

    for (;;) {
        ENetEvent event;

        if (enet_host_service(host->host, &event, 0U) <= 0) {
            break;
        }

        switch (event.type) {
        case ENET_EVENT_TYPE_CONNECT:
            handle_connect(host, on_event, user, event.peer);

            break;

        case ENET_EVENT_TYPE_DISCONNECT:
            handle_disconnect(host, on_event, user, event.peer);

            break;

        case ENET_EVENT_TYPE_RECEIVE:
            handle_receive(on_event, user, event.peer, event.packet);
            enet_packet_destroy(event.packet);

            break;

        default:
            break;
        }

        // A callback is free to destroy the host it was called for.
        if (host->host == NULL) {
            return;
        }
    }

    tune_peers(host->host);
    enet_host_flush(host->host);
}

void mano_host_flush(mano_host_t *host) {
    if (host == NULL || host->host == NULL) {
        return;
    }

    tune_peers(host->host);
    enet_host_flush(host->host);
}

mano_status_t mano_host_send(mano_host_t *host, mano_message_target_t target,
                             const void *data, size_t size, uint32_t channel,
                             bool *sent) {
    if (host == NULL || sent == NULL) {
        return MANO_ERR_INVALID;
    }

    *sent = false;

    if (size > MAX_PACKET_PAYLOAD || (size > 0U && data == NULL) ||
        channel >= CHANNEL_COUNT) {
        return MANO_ERR_INVALID;
    }

    if (host->host == NULL) {
        return MANO_OK;
    }

    ENetPeer *peer = find_peer(host->host, target.peer);

    if (peer == NULL) {
        return MANO_OK;
    }

    ENetPacket *packet = enet_packet_create(NULL, MESSAGE_HEADER_SIZE + size,
                                            ENET_PACKET_FLAG_RELIABLE);

    if (packet == NULL) {
        return MANO_OK;
    }

    uint8_t *bytes = packet->data;

    mano_bytes_put_u32_le(bytes + MESSAGE_TYPE_OFFSET, target.type);

    mano_bytes_put_u32_le(bytes + MESSAGE_LENGTH_OFFSET, (uint32_t)size);

    if (size > 0U) {
        memcpy(bytes + MESSAGE_HEADER_SIZE, data, size);
    }

    if (enet_peer_send(peer, (enet_uint8)channel, packet) != 0) {
        enet_packet_destroy(packet);
        return MANO_OK;
    }

    *sent = true;

    return MANO_OK;
}

size_t mano_host_queued_bytes(const mano_host_t *host,
                              mano_queue_probe_t probe) {
    if (host == NULL || host->host == NULL) {
        return 0U;
    }

    const ENetPeer *target = find_peer(host->host, probe.peer);

    if (target == NULL) {
        return 0U;
    }

    // Reliable data already on the wire counts first: it occupies the window,
    // so the queue behind it is what a bulk sender still has room to fill.
    size_t total = (size_t)target->reliableDataInTransit;

    if (total >= probe.cap) {
        return total;
    }

    total += queued_command_bytes(&target->outgoingSendReliableCommands,
                                  probe.cap - total);

    if (total >= probe.cap) {
        return total;
    }

    return total +
           queued_command_bytes(&target->outgoingCommands, probe.cap - total);
}

void mano_host_disconnect(mano_host_t *host, uint32_t peer) {
    if (host == NULL || host->host == NULL) {
        return;
    }

    ENetPeer *target = find_peer(host->host, peer);

    if (target != NULL) {
        enet_peer_disconnect(target, 0U);
        enet_host_flush(host->host);
    }
}

bool mano_host_peer_is_local(const mano_host_t *host, uint32_t peer) {
    if (host == NULL || host->host == NULL) {
        return false;
    }

    const ENetPeer *target = find_peer(host->host, peer);

    if (target == NULL) {
        return false;
    }

    // The address is read as a number, not as text: a textual prefix test both
    // depends on ENet's formatter and lets a name such as "127.evil" pass.
    // These hosts are built IPv4-only, so the 32-bit field is the whole story;
    // IPv6 loopback never reaches this code because no such host is created.
    const uint32_t address = ENET_NET_TO_HOST_32(target->address.host);

    return (address >> 24U) == 127U;
}

void mano_host_disconnect_all(mano_host_t *host) {
    if (host == NULL || host->host == NULL) {
        return;
    }

    for (size_t index = 0U; index < host->host->peerCount; ++index) {
        ENetPeer *peer = &host->host->peers[index];

        if (peer->state == ENET_PEER_STATE_CONNECTED) {
            enet_peer_disconnect(peer, 0U);
        }
    }

    enet_host_flush(host->host);
}
