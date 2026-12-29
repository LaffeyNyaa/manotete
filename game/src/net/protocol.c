#include "manotete/game/net/protocol.h"

#include <string.h>

#include "manotete/game/net/protocol_item.h"

#define MANO_MIN_SIZE_SLOTS 69U

static const uint32_t message_min_sizes[MANO_MIN_SIZE_SLOTS] = {
    0U,
    (uint32_t)sizeof(mano_message_hello_t),
    (uint32_t)sizeof(mano_message_welcome_t),
    (uint32_t)sizeof(mano_message_reject_t),
    // The room snapshot, the catalog batch and the cooldown batch ride as
    // tag-length-value packets, so their floor is one minimal field.
    3U,
    3U,
    (uint32_t)sizeof(mano_message_catalog_end_t),
    (uint32_t)sizeof(mano_message_catalog_remove_t),
    (uint32_t)sizeof(mano_message_upload_offer_t),
    (uint32_t)sizeof(mano_message_upload_end_t),
    (uint32_t)sizeof(mano_message_upload_request_t),
    0U,
    (uint32_t)sizeof(mano_message_resource_need_t),
    (uint32_t)sizeof(mano_message_resource_part_t),
    (uint32_t)sizeof(mano_message_resource_ready_t),
    (uint32_t)sizeof(mano_message_catalog_state_t),
    (uint32_t)sizeof(mano_message_claim_t),
    0U,
    (uint32_t)sizeof(mano_message_enter_accepted_t),
    (uint32_t)sizeof(mano_message_chat_t),
    (uint32_t)sizeof(mano_message_voice_t),
    3U,
    (uint32_t)sizeof(mano_message_move_t),
    (uint32_t)sizeof(mano_message_teleport_t),
    (uint32_t)sizeof(mano_message_stand_t),
    (uint32_t)sizeof(mano_message_expression_t),
    (uint32_t)sizeof(mano_message_admin_login_t),
    (uint32_t)sizeof(mano_message_admin_result_t),
    (uint32_t)sizeof(mano_message_kick_t),
    0U,
    (uint32_t)sizeof(mano_message_ping_t),
    (uint32_t)sizeof(mano_message_ping_t),
    (uint32_t)sizeof(mano_message_roles_t),
    (uint32_t)sizeof(mano_message_role_denied_t),
    (uint32_t)sizeof(mano_message_history_t),
    (uint32_t)sizeof(mano_message_voice_status_t),
    (uint32_t)sizeof(mano_message_chat_rejected_t),
    (uint32_t)sizeof(mano_message_wait_status_t),
    (uint32_t)sizeof(mano_message_global_music_t),
    0U,
    (uint32_t)sizeof(mano_message_room_closed_t),
    (uint32_t)sizeof(mano_message_claim_t),
    (uint32_t)sizeof(mano_message_bot_request_t),
    (uint32_t)sizeof(mano_message_bot_request_t),
    (uint32_t)sizeof(mano_message_bot_list_t),
    (uint32_t)sizeof(mano_message_bot_state_t),
    (uint32_t)sizeof(mano_message_bot_entry_t),
    (uint32_t)sizeof(mano_message_bot_result_t),
    (uint32_t)sizeof(mano_message_broadcast_t),
    (uint32_t)sizeof(mano_message_script_state_t),
    (uint32_t)sizeof(mano_message_script_line_t),
    (uint32_t)sizeof(mano_message_query_t),
    (uint32_t)sizeof(mano_message_query_reply_t),
    (uint32_t)sizeof(mano_message_script_add_t),
    (uint32_t)sizeof(mano_message_script_remove_t),
    (uint32_t)sizeof(mano_message_script_play_t),
    (uint32_t)sizeof(mano_message_script_stop_t),
    (uint32_t)sizeof(mano_message_script_list_t),
    (uint32_t)sizeof(mano_message_script_result_t),
    0U,
    (uint32_t)sizeof(mano_message_item_record_t),
    (uint32_t)sizeof(mano_message_item_record_t),
    (uint32_t)sizeof(mano_message_item_delete_t),
    (uint32_t)sizeof(mano_message_item_action_request_t),
    (uint32_t)sizeof(mano_message_item_sync_confirm_t),
    (uint32_t)sizeof(mano_message_item_list_t),
    (uint32_t)sizeof(mano_message_item_list_t),
    (uint32_t)sizeof(mano_message_item_result_t),
    (uint32_t)sizeof(mano_message_item_event_t),
};

uint32_t mano_chunk_count_of(uint64_t total_size) {
    return (uint32_t)((total_size + MANO_CHUNK_SIZE - 1U) / MANO_CHUNK_SIZE);
}

size_t mano_message_min_size(mano_msg_t type) {
    const size_t index = (size_t)type;

    if (index >= MANO_MIN_SIZE_SLOTS) {
        return 0U;
    }

    return message_min_sizes[index];
}

mano_msg_t mano_msg_from_wire(uint32_t type) {
    if (type < (uint32_t)MANO_MSG_HELLO ||
        type > (uint32_t)MANO_MSG_ITEM_EVENT) {
        return MANO_MSG_UNKNOWN;
    }

    return (mano_msg_t)type;
}

const char *mano_wire_text(const char *field, size_t capacity,
                           size_t *out_size) {
    if (field == NULL || capacity == 0U) {
        if (out_size != NULL) {
            *out_size = 0U;
        }

        return "";
    }

    const char *end = memchr(field, 0, capacity);
    const size_t size = end != NULL ? (size_t)(end - field) : capacity;

    if (out_size != NULL) {
        *out_size = size;
    }

    return field;
}

bool mano_game_version_matches(const char *game_version,
                               size_t game_version_size, const char *expected,
                               size_t expected_size) {
    size_t size = 0U;
    const char *text = mano_wire_text(game_version, game_version_size, &size);

    return size == expected_size &&
           (size == 0U || memcmp(text, expected, size) == 0);
}
