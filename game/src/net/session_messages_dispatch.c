#include <string.h>

#include "manotete/game/net/protocol.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_bots.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_items.h"
#include "manotete/game/net/session_messages.h"
#include "manotete/game/net/session_messages_catalog.h"
#include "manotete/game/net/session_messages_room.h"
#include "manotete/game/net/session_messages_voice.h"
#include "manotete/game/net/session_room.h"

void mano_session_handle_client_packet(mano_session_t *session,
                                       uint32_t peer_id, uint32_t type,
                                       const void *data, size_t size) {
    if (session == NULL || type >= MANO_MSG_COUNT) {
        return;
    }

    switch ((mano_msg_t)type) {
    case MANO_MSG_WELCOME:
        mano_session_apply_welcome(session, data, size);
        break;
    case MANO_MSG_REJECT:
        mano_session_apply_reject(session, data, size);
        break;
    case MANO_MSG_ROOM_STATE:
        mano_session_apply_room_state_packet(session, data, size);
        break;
    case MANO_MSG_CATALOG_ENTRY:
        mano_session_apply_catalog_batch(session, data, size);
        break;
    case MANO_MSG_CATALOG_END:
        mano_session_apply_catalog_end(session);
        break;
    case MANO_MSG_CATALOG_REMOVE:
        mano_session_apply_catalog_remove(session, data, size);
        break;
    case MANO_MSG_UPLOAD_REQUEST:
        mano_session_apply_upload_request(session, data, size);
        break;
    case MANO_MSG_UPLOAD_DONE:
        mano_session_apply_upload_done(session, data, size);
        break;
    case MANO_MSG_RESOURCE_PART:
        mano_session_apply_resource_part(session, data, size);
        break;
    case MANO_MSG_RESOURCE_READY:
        mano_session_apply_resource_ready(session, data, size);
        break;
    case MANO_MSG_ENTER_ACCEPTED:
        mano_session_apply_enter_accepted(session, data, size);
        break;
    case MANO_MSG_CHAT:
    case MANO_MSG_BROADCAST:
        mano_session_apply_chat(session, type, data, size);
        break;
    case MANO_MSG_VOICE:
        mano_session_apply_voice_chunk(session, data, size);
        break;
    case MANO_MSG_VOICE_STATUS:
        mano_session_apply_voice_status(session, data, size);
        break;
    case MANO_MSG_COOLDOWN:
        mano_session_apply_cooldown_batch(session, data, size);
        break;
    case MANO_MSG_CHAT_REJECTED:
        mano_session_apply_chat_rejected(session, data, size);
        break;
    case MANO_MSG_WAIT_STATUS:
        mano_session_apply_wait_status(session, data, size);
        break;
    case MANO_MSG_GLOBAL_MUSIC:
        mano_session_apply_global_music(session, data, size);
        break;
    case MANO_MSG_ROOM_CLOSED:
        mano_session_apply_room_closed(session, data, size);
        break;
    case MANO_MSG_ROLES:
        mano_session_apply_roles_message(session, data, size);
        break;
    case MANO_MSG_ADMIN_RESULT:
        if (size >= sizeof(mano_message_admin_result_t)) {
            const mano_session_context_t *ctx =
                (const mano_session_context_t *)mano_session_context(session);

            if (ctx != NULL && ctx->room != NULL) {
                ctx->room->admin_logged =
                    ((const mano_message_admin_result_t *)data)->ok != 0U;
            }
        }

        break;
    case MANO_MSG_KICKED:
        mano_session_room_set_error(session, "kickedFromRoom", 14U);
        break;
    case MANO_MSG_BOT_LIST:
        mano_session_bot_apply_list(session, data, size);
        break;
    case MANO_MSG_BOT_STATE:
        mano_session_bot_apply_state(session, data, size);
        break;
    case MANO_MSG_BOT_ENTRY:
        mano_session_bot_apply_entry(session, data, size);
        break;
    case MANO_MSG_BOT_RESULT:
        mano_session_bot_apply_result(session, data, size);
        break;
    case MANO_MSG_SCRIPT_STATE:
        mano_session_apply_script_state(session, data, size);
        break;
    case MANO_MSG_SCRIPT_LINE:
        mano_session_apply_script_line(session, data, size);
        break;
    case MANO_MSG_SCRIPT_LIST:
        mano_session_apply_script_list(session, data, size);
        break;
    case MANO_MSG_SCRIPT_RESULT:
        mano_session_apply_script_result(session, data, size);
        break;
    case MANO_MSG_ITEM_LIST:
        mano_session_items_apply_list(session, data, size);
        break;
    case MANO_MSG_ITEM_DELETE:
        if (size >= sizeof(mano_message_item_delete_t)) {
            mano_session_items_apply_delete(
                session, (const mano_message_item_delete_t *)data);
        }

        break;
    case MANO_MSG_ITEM_RESULT:
        if (size >= sizeof(mano_message_item_result_t)) {
            mano_session_items_apply_result(
                session, (const mano_message_item_result_t *)data);
        }

        break;
    case MANO_MSG_ITEM_EVENT:
        if (size >= sizeof(mano_message_item_event_t)) {
            mano_session_items_apply_event(
                session, (const mano_message_item_event_t *)data);
        }

        break;
    default:
        break;
    }

    (void)peer_id;
}
