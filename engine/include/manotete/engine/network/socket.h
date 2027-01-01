#ifndef MANO_ENGINE_NETWORK_SOCKET_H
#define MANO_ENGINE_NETWORK_SOCKET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

/// An IPv4 endpoint in host byte order.
typedef struct {
    uint32_t host;
    uint16_t port;
} mano_net_address_t;

/// One bound UDP socket; the handle is opaque and owns the descriptor.
typedef struct mano_net_socket mano_net_socket_t;

/// @return Whether `address` names an IPv4 loopback endpoint.
bool mano_net_address_is_loopback(mano_net_address_t address);

/// Resolves `host` (a dotted quad or a name) to its first IPv4 address.
/// @return OK with `address` filled, or ERR_NOT_FOUND when nothing resolves.
mano_status_t mano_net_address_resolve(const char *host, size_t host_size,
                                       uint16_t port,
                                       mano_net_address_t *address);

/// Opens a UDP socket, bound to `port`; port 0 lets the system pick one for a
/// client. The socket is non-blocking and its buffers are enlarged.
/// @return The new handle, or NULL when the socket cannot be created or bound.
mano_net_socket_t *mano_net_socket_open(uint16_t port);

/// Releases the socket; NULL is a no-op.
void mano_net_socket_close(mano_net_socket_t *socket);

/// Sends one datagram; a datagram the socket cannot take this instant is
/// dropped, which loss recovery handles.
void mano_net_socket_send(mano_net_socket_t *socket, mano_net_address_t to,
                          const uint8_t *data, size_t size);

/// Receives one datagram into `buffer`.
/// @return True with `from` and `size` filled when a datagram is pending.
bool mano_net_socket_receive(mano_net_socket_t *socket, uint8_t *buffer,
                             size_t capacity, mano_net_address_t *from,
                             size_t *size);

#endif // MANO_ENGINE_NETWORK_SOCKET_H
