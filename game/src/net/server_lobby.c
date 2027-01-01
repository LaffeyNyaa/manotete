#include "manotete/game/net/server_lobby.h"

#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"

uint32_t mano_standing_anchor(const mano_message_player_t *presence) {
    if (presence == NULL || mano_standing_counts(presence) != MANO_OK) {
        return 0U;
    }

    return presence->stand != 0U ? presence->stand : presence->id;
}

mano_status_t mano_standing_counts(const mano_message_player_t *presence) {
    if (presence != NULL && presence->in_game != 0U &&
        presence->observer == 0U && presence->bot == 0U) {
        return MANO_OK;
    }

    return MANO_ERR_INVALID;
}

size_t mano_standing_group_size(const mano_play_player_t *room,
                                size_t room_count, uint32_t anchor,
                                int32_t scene) {
    if (room == NULL || anchor == 0U) {
        return 0U;
    }

    size_t count = 0U;

    for (size_t index = 0U; index < room_count; ++index) {
        const mano_message_player_t *info = &room[index].info;

        if (mano_standing_counts(info) == MANO_OK && info->scene == scene &&
            mano_standing_anchor(info) == anchor) {
            ++count;
        }
    }

    return count;
}

void mano_server_history_push(mano_server_data_t *data,
                              const mano_server_history_line_t *line) {
    if (data == NULL || line == NULL) {
        return;
    }

    MANO_NET_LIST_PUSH(&data->history, *line);

    while (data->history.count > MANO_SERVER_HISTORY_LIMIT) {
        MANO_NET_LIST_REMOVE_AT(&data->history, 0U);
    }
}
