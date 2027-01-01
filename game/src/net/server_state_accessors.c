#include "manotete/game/net/server_state_accessors.h"

#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_ops.h"

mano_server_peer_t *mano_server_peer_by_id(mano_server_data_t *data,
                                           uint32_t id) {
    if (data == NULL || id == 0U) {
        return NULL;
    }

    for (size_t index = 0U; index < data->peers.count; ++index) {
        if (data->peers.items[index].id == id &&
            mano_holds_slot(&data->peers.items[index])) {
            return &data->peers.items[index];
        }
    }

    return NULL;
}

const mano_server_peer_t *
mano_server_peer_by_id_const(const mano_server_data_t *data, uint32_t id) {
    return mano_server_peer_by_id((mano_server_data_t *)data, id);
}

mano_server_peer_t *mano_server_peer_by_net(mano_server_data_t *data,
                                            const mano_net_peer_t *net_peer) {
    if (data == NULL || net_peer == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < data->peers.count; ++index) {
        if (data->peers.items[index].net_peer == net_peer) {
            return &data->peers.items[index];
        }
    }

    return NULL;
}

mano_server_catalog_entry_t *mano_server_catalog_find(mano_server_data_t *data,
                                                      uint32_t owner,
                                                      const char *rel,
                                                      size_t rel_size) {
    if (data == NULL || rel == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < data->catalog.count; ++index) {
        mano_server_catalog_entry_t *entry = &data->catalog.items[index];

        if (entry->owner == owner &&
            mano_net_text_equal(
                entry->rel, mano_text_length(entry->rel, sizeof(entry->rel)),
                rel, rel_size)) {
            return entry;
        }
    }

    return NULL;
}

mano_server_catalog_entry_t *
mano_server_catalog_find_hash(mano_server_data_t *data,
                              const uint8_t hash[MANO_HASH_SIZE]) {
    if (data == NULL || hash == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < data->catalog.count; ++index) {
        if (mano_net_hash_equal(data->catalog.items[index].hash, hash) ==
            MANO_OK) {
            return &data->catalog.items[index];
        }
    }

    return NULL;
}

mano_server_resource_t *
mano_server_resource_by_hash(mano_server_data_t *data,
                             const uint8_t hash[MANO_HASH_SIZE]) {
    if (data == NULL || hash == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < data->resources.count; ++index) {
        if (mano_net_hash_equal(data->resources.items[index].hash, hash) ==
            MANO_OK) {
            return &data->resources.items[index];
        }
    }

    return NULL;
}

mano_server_role_t *mano_server_role_by_id(mano_server_data_t *data,
                                           const char *character_id,
                                           size_t character_id_size) {
    if (data == NULL || character_id == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < data->roles.count; ++index) {
        mano_server_role_t *role = &data->roles.items[index];

        if (mano_net_text_equal(role->character_id,
                                mano_text_length(role->character_id,
                                                 sizeof(role->character_id)),
                                character_id, character_id_size)) {
            return role;
        }
    }

    return NULL;
}

mano_message_player_t mano_server_info_of(const mano_server_data_t *data,
                                          uint32_t id) {
    mano_message_player_t info;
    memset(&info, 0, sizeof(info));

    if (data == NULL || id == 0U) {
        return info;
    }

    for (size_t index = 0U; index < data->peers.count; ++index) {
        if (data->peers.items[index].id == id) {
            return data->peers.items[index].info;
        }
    }

    if (data->bots != NULL) {
        const mano_server_bot_t *bot =
            mano_server_bots_by_id((mano_server_bots_t *)data->bots, id);

        if (bot != NULL) {
            return bot->info;
        }
    }

    for (size_t index = 0U; index < data->roles.count; ++index) {
        if (data->roles.items[index].virtual_id == id) {
            return data->roles.items[index].info;
        }
    }

    return info;
}

bool mano_server_is_member(const mano_server_peer_t *peer) {
    return peer != NULL && peer->hello && peer->joined && peer->entered &&
           !peer->observer && !peer->disconnect_at;
}

uint32_t mano_server_member_count(const mano_server_data_t *data) {
    if (data == NULL) {
        return 0U;
    }

    uint32_t count = 0U;

    for (size_t index = 0U; index < data->peers.count; ++index) {
        if (mano_server_is_member(&data->peers.items[index])) {
            ++count;
        }
    }

    if (data->bots != NULL) {
        const mano_server_bot_list_t *bots =
            mano_server_bots_list((mano_server_bots_t *)data->bots);

        if (bots != NULL) {
            for (size_t index = 0U; index < bots->count; ++index) {
                if (mano_bot_in_room(bots->items[index].status)) {
                    ++count;
                }
            }
        }
    }

    return count;
}

void mano_server_build_room_state(const mano_server_data_t *data,
                                  mano_message_room_state_t *out) {
    if (out == NULL) {
        return;
    }

    memset(out, 0, sizeof(*out));

    if (data == NULL || data->room == NULL) {
        return;
    }

    const size_t limit = data->room->players.count < MANO_MAX_PLAYERS
                             ? data->room->players.count
                             : MANO_MAX_PLAYERS;

    out->count = (uint32_t)limit;
    out->global_music_index = data->global_music_index;

    for (size_t index = 0U; index < limit; ++index) {
        out->players[index] = data->room->players.items[index].info;
    }
}

uint32_t mano_server_missing_resources(const mano_server_data_t *data) {
    if (data == NULL) {
        return 0U;
    }

    uint32_t missing = 0U;

    for (size_t index = 0U; index < data->resources.count; ++index) {
        if (!data->resources.items[index].available) {
            ++missing;
        }
    }

    return missing;
}

uint64_t mano_server_available_bytes(const mano_server_data_t *data) {
    if (data == NULL) {
        return 0ULL;
    }

    uint64_t bytes = 0ULL;

    for (size_t index = 0U; index < data->resources.count; ++index) {
        if (data->resources.items[index].available) {
            bytes += data->resources.items[index].size;
        }
    }

    return bytes;
}
