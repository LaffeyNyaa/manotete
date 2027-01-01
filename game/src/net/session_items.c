#include "manotete/game/net/session_items.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/protocol_wire.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_context.h"
#include "manotete/game/net/session_messages.h"
#include "manotete/game/play/room.h"

static const char *mano_session_item_error_key(uint8_t reason) {
    switch ((mano_item_error_t)reason) {
    case MANO_ITEM_ERROR_NOTADMIN:
        return "itemErrorNotAdmin";
    case MANO_ITEM_ERROR_INVALIDNAME:
        return "itemErrorInvalidName";
    case MANO_ITEM_ERROR_CAPACITY:
        return "itemErrorCapacity";
    case MANO_ITEM_ERROR_NOTFOUND:
        return "itemErrorNotFound";
    case MANO_ITEM_ERROR_INVALIDLOCATION:
        return "itemErrorInvalidLocation";
    case MANO_ITEM_ERROR_INVALIDIMAGE:
        return "itemErrorInvalidImage";
    case MANO_ITEM_ERROR_PENDING:
        return "itemErrorPending";
    case MANO_ITEM_ERROR_NONE:
    default:
        return "itemResultOk";
    }
}

static void mano_session_item_definition_from_record(
    const mano_message_item_record_t *record, mano_item_definition_t *out) {
    memset(out, 0, sizeof(*out));
    out->id = record->id;

    out->name = mano_net_str_dup(
        record->name, mano_text_length(record->name, sizeof(record->name)));

    out->description = mano_net_str_dup(
        record->description,
        mano_text_length(record->description, sizeof(record->description)));

    out->has_image = record->has_image != 0U;

    memcpy(out->image_hash.bytes, record->image_hash,
           sizeof(out->image_hash.bytes));

    out->image_size = record->image_size;
    out->where.kind = (mano_item_location_kind_t)record->location_kind;
    out->where.scene = record->scene;

    out->where.character_id = mano_net_str_dup(
        record->character_id,
        mano_text_length(record->character_id, sizeof(record->character_id)));

    out->where.player_uuid = mano_net_str_dup(
        record->player_uuid,
        mano_text_length(record->player_uuid, sizeof(record->player_uuid)));

    out->where.nickname = mano_net_str_dup(
        record->nickname,
        mano_text_length(record->nickname, sizeof(record->nickname)));

    out->where.character_name =
        mano_net_str_dup(record->character_name,
                         mano_text_length(record->character_name,
                                          sizeof(record->character_name)));
}

static void
mano_session_item_event_from_wire(const mano_message_item_event_t *src,
                                  mano_item_action_event_t *out) {
    memset(out, 0, sizeof(*out));
    out->actor = src->actor;
    out->item = src->item;
    out->target = src->target;
    out->scene = src->scene;
    out->kind = (mano_item_action_kind_t)src->kind;
    out->found = src->found != 0U;
    out->has_image = src->has_image != 0U;
    out->view = (mano_item_action_view_t)src->view;

    memcpy(out->image_hash.bytes, src->image_hash,
           sizeof(out->image_hash.bytes));

    out->image_size = src->image_size;

    out->item_name = mano_net_str_dup(
        src->item_name,
        mano_text_length(src->item_name, sizeof(src->item_name)));

    out->item_description = mano_net_str_dup(
        src->item_description,
        mano_text_length(src->item_description, sizeof(src->item_description)));

    out->actor_name = mano_net_str_dup(
        src->actor_name,
        mano_text_length(src->actor_name, sizeof(src->actor_name)));

    out->target_name = mano_net_str_dup(
        src->target_name,
        mano_text_length(src->target_name, sizeof(src->target_name)));

    out->actor_nickname = mano_net_str_dup(
        src->actor_nickname,
        mano_text_length(src->actor_nickname, sizeof(src->actor_nickname)));
}

void mano_session_items_apply_list(mano_session_t *session, const void *data,
                                   size_t size) {
    if (session == NULL || data == NULL) {
        return;
    }

    mano_message_item_list_t header;
    mano_item_record_list_t records;
    memset(&header, 0, sizeof(header));
    memset(&records, 0, sizeof(records));

    if (mano_protocol_wire_decode_item_list((const uint8_t *)data, size,
                                            &header, &records) != MANO_OK) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        MANO_NET_LIST_DESTROY(&records);
        return;
    }

    mano_item_definition_list_t items;
    memset(&items, 0, sizeof(items));
    MANO_NET_LIST_RESERVE(&items, records.count);

    for (size_t index = 0U; index < records.count; ++index) {
        mano_item_definition_t definition;

        mano_session_item_definition_from_record(&records.items[index],
                                                 &definition);

        MANO_NET_LIST_PUSH(&items, definition);
    }

    MANO_NET_LIST_DESTROY(&records);

    if (header.pending != 0U) {
        if (ctx->item_pending_active &&
            header.generation < ctx->pending_item_generation) {
            MANO_NET_LIST_DESTROY(&items);
            return;
        }

        ctx->item_generation = header.generation;
        ctx->item_pending_active = true;
        ctx->item_sync_pending = true;
        MANO_NET_LIST_DESTROY(&items);

        (void)mano_session_client_send(session, MANO_MSG_ITEM_SYNC_CONFIRM,
                                       &header.generation,
                                       sizeof(header.generation));

        return;
    }

    if (header.generation < ctx->item_generation) {
        MANO_NET_LIST_DESTROY(&items);
        return;
    }

    ctx->item_generation = header.generation;
    ctx->item_pending_active = false;
    ctx->item_sync_pending = false;

    (void)mano_play_room_apply_item_list(ctx->room, items.items, items.count);

    for (size_t index = 0U; index < items.count; ++index) {
        mano_item_definition_destroy(&items.items[index]);
    }

    MANO_NET_LIST_DESTROY(&items);
}

void mano_session_items_apply_delete(mano_session_t *session,
                                     const mano_message_item_delete_t *remove) {
    if (session == NULL || remove == NULL) {
        return;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(session);

    if (ctx != NULL) {
        mano_play_room_apply_item_delete(ctx->room, remove->id);
    }
}

void mano_session_items_apply_result(mano_session_t *session,
                                     const mano_message_item_result_t *result) {
    if (session == NULL || result == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    ctx->item_feedback_ok = result->ok != 0U;
    ctx->item_feedback_action = result->action;
    ctx->item_admin_result_action = result->action;
    ctx->item_admin_result_id = result->item_id;
    ctx->item_admin_result_ok = result->ok != 0U;

    const char *key = result->ok != 0U
                          ? "itemResultOk"
                          : mano_session_item_error_key(result->reason);

    (void)mano_net_str_set(&ctx->item_feedback_key, key, strlen(key));
    ctx->item_feedback_seq++;
    ctx->item_admin_result_reason = result->reason;
}

void mano_session_items_apply_event(mano_session_t *session,
                                    const mano_message_item_event_t *event) {
    if (session == NULL || event == NULL) {
        return;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    mano_item_action_event_t decoded;
    mano_session_item_event_from_wire(event, &decoded);
    (void)mano_play_room_handle_item_event(ctx->room, &decoded);
    mano_item_action_event_destroy(&decoded);
}

void mano_session_items_request_list(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->item_list_requested) {
        return;
    }

    ctx->item_list_requested = true;
    const uint32_t unused = 0U;

    (void)mano_session_client_send(session, MANO_MSG_ITEM_LIST_REQUEST, &unused,
                                   sizeof(unused));
}

void mano_session_items_confirm_pending(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || !ctx->item_pending_active) {
        return;
    }

    ctx->item_pending_active = false;
    ctx->item_sync_pending = false;
    const uint32_t generation = ctx->item_generation;

    (void)mano_session_client_send(session, MANO_MSG_ITEM_SYNC_CONFIRM,
                                   &generation, sizeof(generation));
}

void mano_session_items_submit_action(mano_session_t *session,
                                      mano_item_action_kind_t kind,
                                      uint32_t item, uint32_t target) {
    if (session != NULL) {
        mano_session_submit_item_action(session, kind, item, target);
    }
}

void mano_session_items_send_definition(mano_session_t *session,
                                        const mano_item_definition_t *entry,
                                        bool create) {
    if (session == NULL || entry == NULL) {
        return;
    }

    if (create) {
        mano_session_submit_item_create(session, entry);
    } else {
        mano_session_submit_item_update(session, entry);
    }
}

void mano_session_items_submit_image(mano_session_t *session,
                                     const char *source_path,
                                     size_t source_path_size) {
    if (session == NULL || source_path == NULL || source_path_size == 0U) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    (void)mano_net_str_set(&ctx->item_image_source_path, source_path,
                           source_path_size);

    ctx->item_image_pending = true;
}

void mano_session_items_pump_images(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || !ctx->item_image_pending ||
        ctx->item_image_source_path == NULL) {
        return;
    }

    ctx->item_image_pending = false;
    ctx->item_image_result_seq++;
}
