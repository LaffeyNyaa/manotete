#ifndef MANO_GAME_NET_SERVER_PACKET_IO_H
#define MANO_GAME_NET_SERVER_PACKET_IO_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_wire_types.h"
#include "manotete/game/net/server_state.h"

/// @return Borrowed reusable scratch byte buffer for encoded room snapshots.
mano_byte_list_t *mano_server_packet_room_buffer(mano_server_state_t *state);

/// @return Borrowed reusable scratch byte buffer for catalog batches.
mano_byte_list_t *mano_server_packet_catalog_buffer(mano_server_state_t *state);

/// @return Borrowed reusable scratch byte buffer for streaming chunks.
mano_byte_list_t *
mano_server_packet_download_buffer(mano_server_state_t *state);

/// Copies `size` bytes of `data` into an ENet packet with `type` and queues it
/// on `enet_peer`; returns false on allocation failure.
bool mano_server_packet_enqueue(void *enet_peer, uint32_t type,
                                const void *data, size_t size, bool reliable);

#endif // MANO_GAME_NET_SERVER_PACKET_IO_H
