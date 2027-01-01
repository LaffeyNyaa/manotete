#ifndef MANO_GAME_NET_SERVER_ADDRESS_H
#define MANO_GAME_NET_SERVER_ADDRESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// Default port for joining a room.
#define MANO_DEFAULT_JOIN_PORT 13131U

/// Largest rendered server address.
#define MANO_SERVER_ADDRESS_CAPACITY 64U

/// Parses `host:port` into a host buffer and port. IPv6 literals in brackets
/// are accepted; `out_host` must hold `MANO_SERVER_ADDRESS_CAPACITY` bytes.
/// @return OK when the address has a valid non-empty host and a port in
/// 1..65535; `*out_port` receives `MANO_DEFAULT_JOIN_PORT` when omitted.
mano_status_t mano_server_address_parse(const char *text, size_t size,
                                        char *out_host, size_t host_capacity,
                                        uint16_t *out_port);

/// @return Canonical `host:port` rendering of `text`, caller frees; an empty
/// string when unparsable.
mano_text_result_t mano_server_address_canonical(const char *text, size_t size);

/// @return malloc'ed canonical `host:port` from its parts; caller frees.
mano_text_result_t mano_make_server_address(const char *host, size_t host_size,
                                            uint16_t port);

#endif // MANO_GAME_NET_SERVER_ADDRESS_H
