#ifndef MANO_GAME_NET_SERVER_ROLES_H
#define MANO_GAME_NET_SERVER_ROLES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/net/server_state.h"

/// Builds the roles payload from `state`'s role table.
mano_message_roles_t mano_server_roles_payload(const mano_server_data_t *data);

/// Sends the current role table to every entered, logged-in peer.
void mano_server_roles_broadcast(mano_server_state_t *state);

/// Sends a role's retained history to `peer_id` in chunks.
void mano_server_history_send(mano_server_state_t *state, uint32_t peer_id,
                              const char *character_id,
                              size_t character_id_size);

/// Adds a history line to a unique role's retained store, trimming to the cap.
void mano_server_history_push(mano_server_data_t *data,
                              const mano_server_history_line_t *line);

/// @return The spawn scene for a joining player, or -1 when the map has none.
int32_t mano_server_spawn_scene(const mano_server_data_t *data);

#endif // MANO_GAME_NET_SERVER_ROLES_H
