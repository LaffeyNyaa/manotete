#include "manotete/game/net/server_bots_sync.h"

#include <stdlib.h>

#include "manotete/game/net/bot_voice_wait_queue.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots.h"

mano_uint32_list_t mano_orphaned_bot_ids(const mano_server_bot_list_t *bots,
                                         const mano_server_peer_list_t *peers) {
    mano_uint32_list_t result = {0};

    if (bots == NULL) {
        return result;
    }

    for (size_t index = 0U; index < bots->count; ++index) {
        const uint32_t provider = bots->items[index].resource_peer;
        bool present = false;

        if (peers != NULL) {
            for (size_t peer = 0U; peer < peers->count; ++peer) {
                if (peers->items[peer].id == provider) {
                    present = true;
                    break;
                }
            }
        }

        if (!present) {
            MANO_NET_LIST_PUSH(&result, bots->items[index].player_id);
        }
    }

    return result;
}

void mano_server_bots_sync(mano_server_bots_t *controller,
                           const mano_server_peer_list_t *peers) {
    if (controller == NULL) {
        return;
    }

    const mano_uint32_list_t orphans =
        mano_orphaned_bot_ids(mano_server_bots_list(controller), peers);

    for (size_t index = 0U; index < orphans.count; ++index) {
        mano_server_bots_remove(controller, orphans.items[index]);
    }

    free(orphans.items);
}
