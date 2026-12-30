#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/net/moderation.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots_speech.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/wire_writer.h"

void mano_server_handle_broadcast(mano_server_state_t *state, uint32_t peer_id,
                                  const char *text, size_t text_size) {
    if (state == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || !peer->ingame || !peer->admin) {
        return;
    }

    if (mano_net_text_empty(text, text_size)) {
        return;
    }

    const mano_moderation_result_t review =
        mano_moderation_review_chat(text, text_size);

    if (review.blocked) {
        mano_message_chat_rejected_t rejected;
        memset(&rejected, 0, sizeof(rejected));
        rejected.reason = (uint32_t)review.category;

        (void)mano_server_packet_enqueue(peer->enet_peer,
                                         MANO_MSG_CHAT_REJECTED, &rejected,
                                         sizeof(rejected), true);

        mano_log_message(MANO_LOG_LEVEL_WARNING, "logBroadcastBlocked");
        return;
    }

    mano_message_broadcast_t message;
    memset(&message, 0, sizeof(message));

    mano_wire_writer_t *writer =
        mano_wire_writer_create(message.text, sizeof(message.text));

    if (writer != NULL) {
        mano_wire_writer_copy(writer, text, text_size);
        mano_wire_writer_destroy(writer);
    }

    (void)mano_server_state_send(state, 0U, MANO_MSG_BROADCAST, &message,
                                 sizeof(message), true);

    /* A broadcast is a room-wide utterance: it ignores every scene's existing
       cooldown, yet opens the same one everywhere so each scene can reject the
       utterance that would immediately follow it. */
    const uint64_t now = mano_net_ticks();
    mano_byte_list_t *buffer = mano_server_packet_catalog_buffer(state);
    mano_cooldown_list_t cooldowns = {0};

    for (uint32_t scene = 0U; scene < MANO_MAX_SCENES; ++scene) {
        if (data->room == NULL || scene >= data->room->map.scenes.count) {
            break;
        }

        data->cooldown_until[scene] = now + MANO_SERVER_CHAT_COOLDOWN_MS;
        mano_message_cooldown_t cooldown;
        memset(&cooldown, 0, sizeof(cooldown));
        cooldown.scene = (int32_t)scene;
        cooldown.remaining_ms = MANO_SERVER_CHAT_COOLDOWN_MS;
        MANO_NET_LIST_PUSH(&cooldowns, cooldown);
    }

    if (cooldowns.count > 0U && buffer != NULL) {
        buffer->count = 0U;

        if (mano_protocol_wire_encode_cooldown_batch(
                cooldowns.items, cooldowns.count, buffer) == MANO_OK) {
            (void)mano_server_state_send(state, 0U, MANO_MSG_COOLDOWN,
                                         buffer->items, buffer->count, true);
        }
    }

    free(cooldowns.items);
    mano_bot_hear_broadcast(state, text, text_size);
}
