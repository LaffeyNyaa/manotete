#include "manotete/game/net/server_packet_io.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <enet/enet.h>

#include "manotete/game/net/protocol_core.h"
#include "manotete/game/net/server_private.h"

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

bool mano_server_packet_enqueue(void *enet_peer, uint32_t type,
                                const void *data, size_t size, bool reliable) {
    if (enet_peer == NULL || type >= MANO_MSG_COUNT) {
        return false;
    }

    ENetPacket *packet = enet_packet_create(
        data, size, reliable ? ENET_PACKET_FLAG_RELIABLE : 0U);

    if (packet == NULL) {
        return false;
    }

    packet->userData = (void *)(uintptr_t)type;

    if (enet_peer_send((ENetPeer *)enet_peer, reliable ? 0U : 1U, packet) < 0) {
        enet_packet_destroy(packet);
        return false;
    }

    return true;
}
