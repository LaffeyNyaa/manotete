#ifndef MANO_GAME_NET_SERVER_PRIVATE_H
#define MANO_GAME_NET_SERVER_PRIVATE_H

#include "manotete/game/net/protocol_wire_types.h"
#include "manotete/game/net/server_state.h"

/// Borrowed reusable scratch buffers owned by the server state. Only the
/// server implementation modules use these accessors.
mano_byte_list_t *mano_server_private_room_buffer(mano_server_state_t *state);

mano_byte_list_t *
mano_server_private_catalog_buffer(mano_server_state_t *state);

mano_byte_list_t *
mano_server_private_download_buffer(mano_server_state_t *state);

#endif // MANO_GAME_NET_SERVER_PRIVATE_H
