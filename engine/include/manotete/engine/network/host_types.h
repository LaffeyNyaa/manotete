#ifndef MANO_ENGINE_NETWORK_HOST_TYPES_H
#define MANO_ENGINE_NETWORK_HOST_TYPES_H

#include <stddef.h>
#include <stdint.h>

/// Kinds of events reported by `mano_host_poll`.
typedef enum mano_event_kind {
    MANO_EVENT_CONNECTED = 0,
    MANO_EVENT_DISCONNECTED,
    MANO_EVENT_RECEIVE,
    MANO_EVENT_CONNECT_FAILED,
} mano_event_kind_t;

/// Receives one polled event. `data` is the received payload for a RECEIVE
/// event and NULL otherwise; it is borrowed and stays valid only until the
/// callback returns. `user` is the context passed to
/// `mano_host_poll` unchanged.
typedef void (*mano_event_fn_t)(mano_event_kind_t kind, uint32_t peer,
                                uint32_t type, const void *data, size_t size,
                                void *user);

/// What a server binds. Both halves are bare integers, so handed over
/// separately a swap would silently cap the room at the port number rather than
/// refuse to start.
typedef struct mano_listen_limits {
    uint16_t port;
    size_t max_clients;
} mano_listen_limits_t;

/// Whom a message addresses and which message it is. Peer ids and message types
/// share one width, and a swapped pair is still a well-formed packet that no
/// peer ever recognizes.
typedef struct mano_message_target {
    uint32_t peer;
    uint32_t type;
} mano_message_target_t;

/// Whose backlog to measure and where to stop counting. A peer id and a byte
/// cap are both plain counts, so handed over separately a swap would report the
/// number of bytes an id happens to be rather than answer the question. Both
/// are named by every caller: walking the entire backlog is a decision a bulk
/// sender must not inherit, so an unbounded default would hide the one call
/// that wants the exact sum.
typedef struct mano_queue_probe {
    uint32_t peer;
    size_t cap;
} mano_queue_probe_t;

#endif // MANO_ENGINE_NETWORK_HOST_TYPES_H
