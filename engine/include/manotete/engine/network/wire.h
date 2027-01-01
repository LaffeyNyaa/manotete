#ifndef MANO_ENGINE_NETWORK_WIRE_H
#define MANO_ENGINE_NETWORK_WIRE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/network/net_types.h"

/// One decoded datagram; `payload` borrows into the caller's buffer and stays
/// valid until it returns.
typedef struct {
    uint8_t cmd;
    uint8_t channel;
    uint32_t seq;
    uint32_t type;
    uint16_t frag_index;
    uint16_t frag_count;
    uint32_t total_size;
    uint64_t ack_bits;
    const uint8_t *payload;
    size_t size;
} mano_net_datagram_t;

/// Writes a DATA header into `out` and returns the bytes written, or 0 when
/// `capacity` is too small.
size_t mano_net_wire_data(uint8_t *out, size_t capacity, uint8_t channel,
                          uint32_t seq, uint32_t type, uint16_t frag_index,
                          uint16_t frag_count, uint32_t total_size);

/// Writes an ACK header into `out` and returns the bytes written, or 0 when
/// `capacity` is too small.
size_t mano_net_wire_ack(uint8_t *out, size_t capacity, uint8_t channel,
                         uint32_t cum_seq, uint64_t ack_bits);

/// Writes a headerless command (connect, accept, disconnect, ping) into `out`
/// and returns the bytes written, or 0 when `capacity` is too small.
size_t mano_net_wire_command(uint8_t *out, size_t capacity,
                             mano_net_command_t cmd, uint8_t channel);

/// Decodes one datagram; the payload of a DATA datagram borrows `data`.
/// @return OK with `out` filled, or ERR_PARSE when the datagram is malformed.
mano_status_t mano_net_wire_decode(const uint8_t *data, size_t size,
                                   mano_net_datagram_t *out);

#endif // MANO_ENGINE_NETWORK_WIRE_H
