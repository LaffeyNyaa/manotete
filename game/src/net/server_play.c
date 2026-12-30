#include "manotete/game/net/server_play.h"

#include <string.h>

#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_state_accessors.h"

void mano_server_play_sync_room(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    if (data == NULL || data->room == NULL) {
        return;
    }

    MANO_NET_LIST_RESET(&data->room->players);

    for (size_t index = 0U; index < data->peers.count; ++index) {
        const mano_server_peer_t *peer = &data->peers.items[index];

        if (!peer->hello || !peer->ingame || peer->disconnect_at != 0ULL ||
            data->room->players.count >= MANO_MAX_PLAYERS) {
            continue;
        }

        MANO_NET_LIST_PUSH(&data->room->players, (mano_play_player_t){0});

        mano_play_player_t *player =
            &data->room->players.items[data->room->players.count - 1U];

        player->info = peer->info;
        player->info.id = peer->id;
    }

    if (data->bots != NULL) {
        const mano_server_bot_list_t *bots =
            mano_server_bots_list((mano_server_bots_t *)data->bots);

        if (bots != NULL) {
            for (size_t index = 0U;
                 index < bots->count &&
                 data->room->players.count < MANO_MAX_PLAYERS;
                 ++index) {
                if (!mano_bot_in_room(bots->items[index].status)) {
                    continue;
                }

                MANO_NET_LIST_PUSH(&data->room->players,
                                   (mano_play_player_t){0});

                mano_play_player_t *player =
                    &data->room->players.items[data->room->players.count - 1U];

                player->info = bots->items[index].info;
                player->info.bot = 1U;
            }
        }
    }
}

void mano_server_play_restore_roles(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);

    for (size_t index = 0U; index < data->peers.count; ++index) {
        const mano_server_peer_t *peer = &data->peers.items[index];

        if (!peer->entered || peer->ingame) {
            continue;
        }

        const size_t id_size = mano_text_length(
            peer->info.character_id, sizeof(peer->info.character_id));

        if (id_size == 0U) {
            continue;
        }

        mano_server_role_t *role =
            mano_server_role_by_id(data, peer->info.character_id, id_size);

        if (role != NULL && role->unique) {
            role->holder = peer->id;
        }
    }
}
