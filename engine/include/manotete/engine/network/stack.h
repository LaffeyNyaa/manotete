#ifndef MANO_ENGINE_NETWORK_STACK_H
#define MANO_ENGINE_NETWORK_STACK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

/// One reliable UDP connection endpoint; the handle is opaque and owns its
/// peer slots. The peer array is fixed once at creation, so a peer pointer
/// stays valid for the host's lifetime.
typedef struct mano_net_host mano_net_host_t;

/// One remote endpoint the host talks to; the handle is opaque and owned by
/// its host.
typedef struct mano_net_peer mano_net_peer_t;

/// Kinds of events reported while polling a host.
typedef enum {
    MANO_NET_EVENT_CONNECTED = 0,
    MANO_NET_EVENT_DISCONNECTED,
    MANO_NET_EVENT_RECEIVE,
    MANO_NET_EVENT_CONNECT_FAILED,
} mano_net_event_kind_t;

/// One polled event. `data` is the received payload for a RECEIVE event and
/// NULL otherwise; it is borrowed and stays valid only until the event
/// callback returns.
typedef struct {
    mano_net_event_kind_t kind;
    mano_net_peer_t *peer;
    uint32_t type;
    const void *data;
    size_t size;
} mano_net_event_t;

/// Receives every event produced by a poll or flush; the host may be
/// destroyed from inside the callback.
typedef void (*mano_net_event_fn_t)(void *user, const mano_net_event_t *event);

/// Creates a host with `peer_capacity` fixed peer slots.
/// @return The new handle, or NULL when memory runs out.
mano_net_host_t *mano_net_host_create(size_t peer_capacity);

/// Releases the host and every peer; NULL is a no-op.
void mano_net_host_destroy(mano_net_host_t *host);

/// Binds a server socket on `port`.
/// @return OK, ERR_INVALID on a bad argument, ERR_STATE when the host already
/// listens, or ERR_IO when the port cannot be bound.
mano_status_t mano_net_host_listen(mano_net_host_t *host, uint16_t port);

/// Starts connecting the host's first peer slot to `port` at `address`.
/// @return OK, ERR_INVALID on a bad argument, ERR_NOT_FOUND when nothing
/// resolves, or ERR_IO when the socket cannot be opened.
mano_status_t mano_net_host_connect(mano_net_host_t *host, const char *address,
                                    size_t address_size, uint16_t port);

/// Reads every pending datagram, retransmits what expired and drops peers
/// that went silent, reporting each event to `on_event`; `now_ms` is the
/// caller's monotonic clock in milliseconds.
void mano_net_host_poll(mano_net_host_t *host, uint64_t now_ms,
                        mano_net_event_fn_t on_event, void *user);

/// Pumps queued reliable data, answers keepalives and retries a client
/// handshake that has not completed yet.
void mano_net_host_flush(mano_net_host_t *host, uint64_t now_ms);

/// @return Number of peer slots the host owns.
size_t mano_net_host_peer_count(const mano_net_host_t *host);

/// @return The peer in slot `index`, or NULL when out of range.
mano_net_peer_t *mano_net_host_peer(mano_net_host_t *host, size_t index);

/// Queues or sends one message of `type` to `peer`; reliable messages travel
/// fragmented and acknowledged, others go out as one lossy burst. `now_ms` is
/// the caller's monotonic clock in milliseconds.
/// @return OK, ERR_STATE when the peer is unusable, ERR_RANGE when the message
/// exceeds the size limits, or ERR_ALLOC when memory runs out.
mano_status_t mano_net_peer_send(mano_net_peer_t *peer, uint32_t type,
                                 const void *data, size_t size, uint8_t channel,
                                 bool reliable, uint64_t now_ms);

/// @return Reliable bytes the peer still queues or has on the wire and not
/// yet acknowledged, capped at `cap`.
size_t mano_net_peer_queued_bytes(const mano_net_peer_t *peer, size_t cap);

/// Gracefully tells the remote peer this host is leaving and frees the slot,
/// reporting a local DISCONNECTED event to the next poll's caller.
void mano_net_peer_disconnect(mano_net_peer_t *peer);

/// @return Whether the peer completed its handshake.
bool mano_net_peer_is_connected(const mano_net_peer_t *peer);

/// @return The peer's remote IPv4 address in host byte order.
uint32_t mano_net_peer_remote_host(const mano_net_peer_t *peer);

/// Attaches a caller-owned id to the peer, outliving reconnections into the
/// same slot; 0 stays reserved for "no id assigned".
void mano_net_peer_set_user_id(mano_net_peer_t *peer, uint32_t id);

/// @return The attached id, or 0 when none was assigned.
uint32_t mano_net_peer_user_id(const mano_net_peer_t *peer);

#endif // MANO_ENGINE_NETWORK_STACK_H
