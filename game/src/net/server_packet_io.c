#include "manotete/game/net/server_packet_io.h"

#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/network/stack.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/server_private.h"

#define MANO_SERVER_RELIABLE_CHANNEL 0U
#define MANO_SERVER_LOSSY_CHANNEL 1U

mano_byte_list_t *mano_server_packet_room_buffer(mano_server_state_t *state) {
    return mano_server_private_room_buffer(state);
}

mano_byte_list_t *
mano_server_packet_catalog_buffer(mano_server_state_t *state) {
    return mano_server_private_catalog_buffer(state);
}

mano_byte_list_t *
mano_server_packet_download_buffer(mano_server_state_t *state) {
    return mano_server_private_download_buffer(state);
}

mano_status_t mano_server_packet_enqueue(mano_net_peer_t *net_peer,
                                         uint32_t type, const void *data,
                                         size_t size, bool reliable) {
    if (net_peer == NULL || type >= MANO_MSG_COUNT) {
        return MANO_ERR_INVALID;
    }

    return mano_net_peer_send(net_peer, type, data, size,
                              reliable ? MANO_SERVER_RELIABLE_CHANNEL
                                       : MANO_SERVER_LOSSY_CHANNEL,
                              reliable, mano_net_ticks());
}
