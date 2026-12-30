#include "manotete/game/net/server_roles.h"

#include <string.h>

#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"

mano_message_roles_t mano_server_roles_payload(const mano_server_data_t *data) {
    mano_message_roles_t out;
    memset(&out, 0, sizeof(out));

    if (data == NULL) {
        return out;
    }

    const size_t count =
        data->roles.count < MANO_MAX_ROLES ? data->roles.count : MANO_MAX_ROLES;

    out.count = (uint32_t)count;

    for (size_t index = 0U; index < count; ++index) {
        const mano_server_role_t *role = &data->roles.items[index];
        mano_message_role_entry_t *entry = &out.roles[index];

        memcpy(entry->character_id, role->character_id,
               mano_text_length(role->character_id,
                                sizeof(entry->character_id) - 1U));

        memcpy(
            entry->character_name, role->name,
            mano_text_length(role->name, sizeof(entry->character_name) - 1U));

        memcpy(entry->color, role->color, sizeof(entry->color));
        entry->unique = role->unique ? 1U : 0U;
        entry->taken = role->holder != 0U ? 1U : 0U;
        entry->has_preview = role->has_preview ? 1U : 0U;

        if (role->has_preview) {
            memcpy(entry->preview, role->preview, sizeof(entry->preview));
        }
    }

    return out;
}

void mano_server_roles_broadcast(mano_server_state_t *state) {
    if (state == NULL) {
        return;
    }

    const mano_server_data_t *data = mano_server_state_data(state);
    const mano_message_roles_t payload = mano_server_roles_payload(data);

    for (size_t index = 0U; index < data->peers.count; ++index) {
        const mano_server_peer_t *peer = &data->peers.items[index];

        if (!peer->hello || !peer->entered || peer->enet_peer == NULL) {
            continue;
        }

        (void)mano_server_packet_enqueue(peer->enet_peer, MANO_MSG_ROLES,
                                         &payload, sizeof(payload), true);
    }
}

void mano_server_history_send(mano_server_state_t *state, uint32_t peer_id,
                              const char *character_id,
                              size_t character_id_size) {
    if (state == NULL || character_id == NULL) {
        return;
    }

    const mano_server_data_t *data = mano_server_state_data(state);

    const mano_server_role_t *role = mano_server_role_by_id(
        (mano_server_data_t *)data, character_id, character_id_size);

    const mano_server_peer_t *peer =
        mano_server_peer_by_id((mano_server_data_t *)data, peer_id);

    if (role == NULL || peer == NULL || peer->enet_peer == NULL) {
        return;
    }

    for (size_t index = 0U; index < role->history.count; ++index) {
        const mano_server_history_line_t *line = &role->history.items[index];
        mano_message_history_line_t out;
        memset(&out, 0, sizeof(out));

        memcpy(out.name, line->name,
               mano_text_length(line->name, sizeof(out.name) - 1U));

        memcpy(out.text, line->text,
               mano_text_length(line->text, sizeof(out.text) - 1U));

        memcpy(out.color, line->color, sizeof(out.color));
        out.bot = line->bot ? 1U : 0U;
        out.voiced = line->voiced ? 1U : 0U;

        (void)mano_server_packet_enqueue(peer->enet_peer, MANO_MSG_ROLE_HISTORY,
                                         &out, sizeof(out), true);
    }
}

int32_t mano_server_spawn_scene(const mano_server_data_t *data) {
    if (data == NULL || data->room == NULL) {
        return -1;
    }

    return data->room->map.has_spawn_scene ? data->room->map.spawn_scene : -1;
}
