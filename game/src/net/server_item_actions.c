#include <string.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_state_accessors.h"

void mano_server_handle_item_action(
    mano_server_state_t *state, uint32_t peer_id,
    const mano_message_item_action_request_t *request) {
    if (state == NULL || request == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || !peer->ingame || peer->observer) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    if (now < peer->item_search_ready_ms) {
        return;
    }

    int index = -1;

    for (size_t entry = 0U; entry < data->items.count; ++entry) {
        if (data->items.items[entry].id == request->item) {
            index = (int)entry;
            break;
        }
    }

    const bool allowed =
        (index >= 0) && data->items.items[(size_t)index].where.kind ==
                            MANO_ITEM_LOCATION_PLAYER;

    if (!allowed && request->action != MANO_ITEM_ACTION_SEARCH) {
        return;
    }

    mano_message_item_event_t event;
    memset(&event, 0, sizeof(event));
    event.actor = peer_id;
    event.item = request->item;
    event.target = request->target;
    event.scene = peer->info.scene;
    event.kind = request->action;
    event.found = index >= 0 ? 1U : 0U;
    event.view = 0U;

    if (index >= 0) {
        const mano_item_definition_t *definition =
            &data->items.items[(size_t)index];

        event.has_image = definition->has_image ? 1U : 0U;
        event.image_size = definition->image_size;
        memcpy(event.image_hash, definition->image_hash.bytes, MANO_HASH_SIZE);

        if (definition->name != NULL) {
            memcpy(event.item_name, definition->name,
                   strnlen(definition->name, sizeof(event.item_name) - 1U));
        }

        if (definition->description != NULL) {
            memcpy(event.item_description, definition->description,
                   strnlen(definition->description,
                           sizeof(event.item_description) - 1U));
        }

        if (definition->where.nickname != NULL) {
            memcpy(event.actor_nickname, definition->where.nickname,
                   strnlen(definition->where.nickname,
                           sizeof(event.actor_nickname) - 1U));
        }
    }

    memcpy(event.actor_name, peer->info.nickname,
           strnlen(peer->info.nickname, sizeof(event.actor_name) - 1U));

    if (request->target != 0U) {
        const mano_message_player_t target =
            mano_server_info_of(data, request->target);

        memcpy(event.target_name, target.nickname,
               strnlen(target.nickname, sizeof(event.target_name) - 1U));
    }

    if (request->action == MANO_ITEM_ACTION_SEARCH) {
        ((mano_server_peer_t *)peer)->item_search_ready_ms =
            now + MANO_SERVER_CHAT_COOLDOWN_MS;
    }

    (void)mano_server_state_send(state, 0U, MANO_MSG_ITEM_EVENT, &event,
                                 sizeof(event), true);
}
