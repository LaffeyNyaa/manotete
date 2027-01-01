#include "manotete/engine/network/wire.h"

#include <string.h>

#include "manotete/engine/core/bytes.h"
#include "manotete/engine/core/status.h"

static void write_base(uint8_t *out, mano_net_command_t cmd, uint8_t channel,
                       uint32_t seq) {
    out[0] = MANO_NET_PROTOCOL_ID;
    out[1] = (uint8_t)cmd;
    out[2] = channel;
    out[3] = 0U;
    mano_bytes_put_u32_le(out + 4U, seq);
}

size_t mano_net_wire_data(uint8_t *out, size_t capacity, uint8_t channel,
                          uint32_t seq, uint32_t type, uint16_t frag_index,
                          uint16_t frag_count, uint32_t total_size) {
    const size_t size = MANO_NET_BASE_HEADER_SIZE + MANO_NET_DATA_HEADER_EXTRA;

    if (out == NULL || capacity < size) {
        return 0U;
    }

    write_base(out, MANO_NET_CMD_DATA, channel, seq);
    mano_bytes_put_u32_le(out + 8U, type);
    mano_bytes_put_u16_le(out + 12U, frag_index);
    mano_bytes_put_u16_le(out + 14U, frag_count);
    mano_bytes_put_u32_le(out + 16U, total_size);

    return size;
}

size_t mano_net_wire_ack(uint8_t *out, size_t capacity, uint8_t channel,
                         uint32_t cum_seq, uint64_t ack_bits) {
    const size_t size = MANO_NET_BASE_HEADER_SIZE + MANO_NET_ACK_HEADER_EXTRA;

    if (out == NULL || capacity < size) {
        return 0U;
    }

    write_base(out, MANO_NET_CMD_ACK, channel, cum_seq);
    mano_bytes_put_u64_le(out + 8U, ack_bits);

    return size;
}

size_t mano_net_wire_command(uint8_t *out, size_t capacity,
                             mano_net_command_t cmd, uint8_t channel) {
    if (out == NULL || capacity < MANO_NET_BASE_HEADER_SIZE) {
        return 0U;
    }

    write_base(out, cmd, channel, 0U);

    return MANO_NET_BASE_HEADER_SIZE;
}

mano_status_t mano_net_wire_decode(const uint8_t *data, size_t size,
                                   mano_net_datagram_t *out) {
    if (data == NULL || out == NULL || size < MANO_NET_BASE_HEADER_SIZE ||
        data[0] != MANO_NET_PROTOCOL_ID) {
        return MANO_ERR_PARSE;
    }

    memset(out, 0, sizeof(*out));
    out->cmd = data[1];
    out->channel = data[2];
    out->seq = mano_bytes_get_u32_le(data + 4U);

    switch (out->cmd) {
    case MANO_NET_CMD_DATA: {
        if (size < MANO_NET_BASE_HEADER_SIZE + MANO_NET_DATA_HEADER_EXTRA) {
            return MANO_ERR_PARSE;
        }

        out->type = mano_bytes_get_u32_le(data + 8U);
        out->frag_index = mano_bytes_get_u16_le(data + 12U);
        out->frag_count = mano_bytes_get_u16_le(data + 14U);
        out->total_size = mano_bytes_get_u32_le(data + 16U);
        out->payload =
            data + MANO_NET_BASE_HEADER_SIZE + MANO_NET_DATA_HEADER_EXTRA;
        out->size =
            size - MANO_NET_BASE_HEADER_SIZE - MANO_NET_DATA_HEADER_EXTRA;

        return MANO_OK;
    }

    case MANO_NET_CMD_ACK:
        if (size < MANO_NET_BASE_HEADER_SIZE + MANO_NET_ACK_HEADER_EXTRA) {
            return MANO_ERR_PARSE;
        }

        out->ack_bits = mano_bytes_get_u64_le(data + 8U);

        return MANO_OK;

    case MANO_NET_CMD_CONNECT:
    case MANO_NET_CMD_ACCEPT:
    case MANO_NET_CMD_DISCONNECT:
    case MANO_NET_CMD_PING:
        return size == MANO_NET_BASE_HEADER_SIZE ? MANO_OK : MANO_ERR_PARSE;

    default:
        return MANO_ERR_PARSE;
    }
}
