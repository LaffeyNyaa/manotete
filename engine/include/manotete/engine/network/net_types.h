#ifndef MANO_ENGINE_NETWORK_NET_TYPES_H
#define MANO_ENGINE_NETWORK_NET_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/// Protocol version byte every datagram starts with; a receiver drops packets
/// that do not carry it.
#define MANO_NET_PROTOCOL_ID 0x4DU

/// Commands carried in the second byte of every datagram.
typedef enum {
    MANO_NET_CMD_CONNECT = 1,
    MANO_NET_CMD_ACCEPT = 2,
    MANO_NET_CMD_DATA = 3,
    MANO_NET_CMD_ACK = 4,
    MANO_NET_CMD_DISCONNECT = 5,
    MANO_NET_CMD_PING = 6,
} mano_net_command_t;

/// Largest message payload one send accepts; larger payloads must be chunked
/// by the caller, exactly as the old transport required.
#define MANO_NET_MAX_MESSAGE_SIZE (4U * 1024U * 1024U)

/// Payload bytes one datagram carries; small enough for every real MTU, so a
/// 4 MiB message travels as roughly 3500 fragments.
#define MANO_NET_FRAGMENT_SIZE 1200U

/// Reliable bytes allowed on the wire per peer before queueing catches up.
#define MANO_NET_WINDOW_BYTES (1024U * 1024U)

/// Silent interval before a peer emits keepalive traffic.
#define MANO_NET_KEEPALIVE_MS 5000ULL

/// Silence after which a peer is dropped, matching the old transport's
/// disconnect behavior on an unresponsive link.
#define MANO_NET_TIMEOUT_MS 30000ULL

/// Retransmission delay bounds: at least one round trip past jitter, at most
/// long enough to ride out a burst of loss without flooding.
#define MANO_NET_RETRANSMIT_MIN_MS 100ULL
#define MANO_NET_RETRANSMIT_MAX_MS 3000ULL

/// Bitmap width one ACK covers beyond its cumulative sequence.
#define MANO_NET_ACK_BITS 64U

/// How long an unfinished unreliable reassembly waits before it is dropped;
/// its missing fragments are never coming.
#define MANO_NET_UNRELIABLE_TTL_MS 5000ULL

/// Base header every datagram carries: protocol byte, command, channel, pad
/// and a 32-bit sequence, all little-endian.
#define MANO_NET_BASE_HEADER_SIZE 8U

/// Extra fields a DATA datagram carries after the base header.
#define MANO_NET_DATA_HEADER_EXTRA 12U

/// Extra fields an ACK datagram carries after the base header.
#define MANO_NET_ACK_HEADER_EXTRA 8U

/// One queued reliable fragment: its place in the message it belongs to, a
/// heap copy of its payload bytes, when it last went out and how many
/// retransmissions it has burned.
typedef struct {
    uint32_t seq;
    uint32_t type;
    uint32_t total_size;
    uint16_t frag_index;
    uint16_t frag_count;
    uint8_t *data;
    size_t size;
    uint64_t last_send_ms;
    uint16_t retries;
    bool sent;
} mano_net_fragment_t;

/// One channel's outgoing reliable stream: fragments ordered by sequence, the
/// next sequence to hand out and the bytes sent but not yet acknowledged.
typedef struct {
    mano_net_fragment_t *items;
    size_t count;
    size_t capacity;
    uint32_t next_seq;
    size_t sent_bytes;
    uint32_t rtt_ms;
} mano_net_outbox_t;

/// One buffered out-of-order reliable fragment holding its full message
/// metadata, so reassembly can resume once the gap before it closes.
typedef struct {
    uint32_t seq;
    uint32_t type;
    uint32_t total_size;
    uint16_t frag_index;
    uint16_t frag_count;
    uint8_t *data;
    size_t size;
} mano_net_pending_t;

/// One partially received multi-fragment message; `data` is the full-size
/// buffer and `have` marks the fragments already copied into it.
typedef struct {
    uint32_t base_seq;
    uint32_t type;
    uint32_t total_size;
    uint16_t frag_count;
    uint16_t have_count;
    bool reliable;
    uint64_t created_ms;
    uint8_t *data;
    bool *have;
} mano_net_partial_t;

/// One channel's incoming stream: everything below `next_seq` is delivered,
/// out-of-order fragments and unfinished reassemblies are buffered behind it.
typedef struct {
    uint32_t next_seq;
    mano_net_pending_t *pending;
    size_t pending_count;
    size_t pending_capacity;
    mano_net_partial_t *partials;
    size_t partial_count;
    size_t partial_capacity;
} mano_net_inbox_t;

#endif // MANO_ENGINE_NETWORK_NET_TYPES_H
