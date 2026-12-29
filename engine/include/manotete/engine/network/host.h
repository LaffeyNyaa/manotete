#ifndef MANO_ENGINE_NETWORK_HOST_H
#define MANO_ENGINE_NETWORK_HOST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/network/host_types.h"

/// Reliable UDP networking between the lobby server and clients. Peers are
/// tuned for the room's bulk resource sync: ENet's window is raised and its
/// RTT-driven throttle frozen, and the socket buffers are enlarged, because the
/// game services the hosts once per frame and the default 64 KiB window would
/// otherwise cap file transfers at a few MB/s. The handle is opaque and owns
/// its ENet host; a process holds at most one host per instance and services it
/// from one thread.
typedef struct mano_host mano_host_t;

/// Creates a host that has not bound or connected anything yet, and takes a
/// reference on the process-wide ENet library.
/// @return The new handle, or NULL when memory runs out or ENet cannot be
/// initialized.
mano_host_t *mano_host_create(void);

/// Destroys the ENet host, releases the handle and drops its ENet library
/// reference; NULL is a no-op.
void mano_host_destroy(mano_host_t *host);

/// Starts a server that accepts up to `limits.max_clients` peers on
/// `limits.port`.
/// @param listening Receives true when the server bound its port; a host that
/// already has a socket or a zero client limit leaves it false.
/// @return OK with `listening` filled, ERR_INVALID for a NULL host or out
/// parameter, or ERR_ALLOC when the peer id slots cannot be allocated.
mano_status_t mano_host_listen(mano_host_t *host, mano_listen_limits_t limits,
                               bool *listening);

/// Starts connecting this host to the server at `remote_address`, resolved by
/// name or dotted quad, on `port`.
/// @param remote_address Address text of `remote_address_size` bytes, which is
/// copied once because ENet wants a NUL-terminated name.
/// @param connecting Receives true when the connection was started; an empty
/// address, a zero port or a host that already has a socket leaves it false.
/// @return OK with `connecting` filled, ERR_INVALID for a NULL host or out
/// parameter, a NULL `remote_address` or a size of `SIZE_MAX` whose copy would
/// wrap, or ERR_ALLOC when the address or the peer id slots cannot be
/// allocated.
mano_status_t mano_host_connect(mano_host_t *host, const char *remote_address,
                                size_t remote_address_size, uint16_t port,
                                bool *connecting);

/// Services every queued ENet event, reports each one to `on_event` and then
/// flushes the host. `on_event` may be NULL to drop the events; `user` is
/// passed back unchanged to it.
void mano_host_poll(mano_host_t *host, mano_event_fn_t on_event, void *user);

/// Sends queued packets and keeps the connection alive.
void mano_host_flush(mano_host_t *host);

/// Queues one reliable message to `target.peer` as `target.type` on `channel`.
/// @param sent Receives true when the message was queued.
/// @return OK with `sent` filled, or ERR_INVALID for a NULL host or out
/// parameter or a payload that is too large, NULL with a non-zero size, or on
/// a channel the host does not open.
mano_status_t mano_host_send(mano_host_t *host, mano_message_target_t target,
                             const void *data, size_t size, uint32_t channel,
                             bool *sent);

/// Bytes the probed peer still holds in its outgoing queues, including reliable
/// data already sent but not yet acknowledged. A bulk sender uses it to stop
/// queueing faster than the peer drains, because ENet's window only bounds data
/// in flight, not the queued commands behind it.
/// @return Bytes queued for `probe.peer`, up to `probe.cap`; 0 for a NULL host
/// or an unknown peer.
size_t mano_host_queued_bytes(const mano_host_t *host,
                              mano_queue_probe_t probe);

/// Gracefully disconnects `peer` and flushes; an unknown peer is a no-op.
void mano_host_disconnect(mano_host_t *host, uint32_t peer);

/// @return Whether that peer connected from a loopback address, which is the
/// local client of a server this machine also runs; false for a NULL host or an
/// unknown peer.
bool mano_host_peer_is_local(const mano_host_t *host, uint32_t peer);

/// Gracefully tells every connected peer this host is leaving, so remote
/// servers drop it at once.
void mano_host_disconnect_all(mano_host_t *host);

#endif // MANO_ENGINE_NETWORK_HOST_H
