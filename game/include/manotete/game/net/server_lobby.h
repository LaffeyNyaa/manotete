#ifndef MANO_GAME_NET_SERVER_LOBBY_H
#define MANO_GAME_NET_SERVER_LOBBY_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/protocol_room_types.h"
#include "manotete/game/net/server_standing.h"
#include "manotete/game/net/server_state.h"
#include "manotete/game/net/server_types.h"

/// Appends one history line to `data`, trimming to the retention cap.
void mano_server_history_push(mano_server_data_t *data,
                              const mano_server_history_line_t *line);

#endif // MANO_GAME_NET_SERVER_LOBBY_H
