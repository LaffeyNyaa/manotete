#include "manotete/game/net/session_commands.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/session_private.h"
#include "manotete/game/net/wire_writer.h"

uint32_t mano_session_commands_cooldown(const mano_session_t *session,
                                        uint64_t now_ms) {
    if (session == NULL) {
        return 0U;
    }

    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    uint32_t remaining = 0U;

    for (size_t index = 0U; index < ctx->cooldowns.count; ++index) {
        const mano_message_cooldown_t *entry = &ctx->cooldowns.items[index];

        if (entry->remaining_ms > remaining) {
            remaining = entry->remaining_ms;
        }
    }

    (void)now_ms;
    return remaining;
}

void mano_session_commands_send_chat(mano_session_t *session, const char *text,
                                     size_t text_size, mano_tts_tone_t tone) {
    if (session == NULL || text == NULL || text_size == 0U ||
        mano_session_commands_cooldown(session, mano_net_ticks()) > 0U) {
        return;
    }

    mano_message_chat_t message;
    memset(&message, 0, sizeof(message));
    message.tone = (uint8_t)tone;

    mano_wire_writer_t *writer =
        mano_wire_writer_create(message.text, sizeof(message.text));

    if (writer == NULL) {
        return;
    }

    mano_wire_writer_copy(writer, text, text_size);
    mano_wire_writer_destroy(writer);

    if (mano_session_client_send(session, MANO_MSG_CHAT, &message,
                                 sizeof(message)) == MANO_OK) {
        mano_session_context_t *ctx = mano_session_context(session);
        ctx->chat_sent_ticks = mano_net_ticks();
    }
}

void mano_session_commands_submit_chat(mano_session_t *session,
                                       const char *text, size_t text_size,
                                       mano_tts_tone_t tone) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    const uint64_t now = mano_net_ticks();
    const uint32_t cooldown = mano_session_commands_cooldown(session, now);

    if (cooldown > 0U) {
        (void)mano_net_str_set(&ctx->loading_detail, "chat cooldown", 13U);
        return;
    }

    if (now - ctx->chat_sent_ticks < MANO_SERVER_CHAT_COOLDOWN_MS) {
        return;
    }

    mano_session_commands_send_chat(session, text, text_size, tone);
}

void mano_session_commands_send_move(mano_session_t *session, int32_t scene) {
    if (session == NULL) {
        return;
    }

    mano_message_move_t message = {.scene = scene};

    (void)mano_session_client_send(session, MANO_MSG_MOVE, &message,
                                   sizeof(message));
}

void mano_session_commands_send_teleport(mano_session_t *session,
                                         uint32_t target) {
    if (session == NULL) {
        return;
    }

    mano_message_teleport_t message = {.target = target};

    (void)mano_session_client_send(session, MANO_MSG_TELEPORT, &message,
                                   sizeof(message));
}

void mano_session_commands_send_stand(mano_session_t *session,
                                      uint32_t target) {
    if (session == NULL) {
        return;
    }

    mano_message_stand_t message = {.target = target};

    (void)mano_session_client_send(session, MANO_MSG_STAND, &message,
                                   sizeof(message));
}

void mano_session_commands_send_expression(mano_session_t *session,
                                           uint32_t index) {
    if (session == NULL) {
        return;
    }

    mano_message_expression_t message = {.index = index};

    (void)mano_session_client_send(session, MANO_MSG_EXPRESSION, &message,
                                   sizeof(message));
}

void mano_session_commands_send_admin_login(mano_session_t *session,
                                            const char *password,
                                            size_t password_size) {
    if (session == NULL || password == NULL) {
        return;
    }

    mano_message_admin_login_t message;
    memset(&message, 0, sizeof(message));

    memcpy(message.password, password,
           password_size < sizeof(message.password)
               ? password_size
               : sizeof(message.password) - 1U);

    (void)mano_session_client_send(session, MANO_MSG_ADMIN_LOGIN, &message,
                                   sizeof(message));
}

void mano_session_commands_send_kick(mano_session_t *session, uint32_t target) {
    if (session == NULL) {
        return;
    }

    mano_message_kick_t message = {.target = target};

    (void)mano_session_client_send(session, MANO_MSG_KICK, &message,
                                   sizeof(message));
}

void mano_session_commands_submit_item_action(mano_session_t *session,
                                              mano_item_action_kind_t kind,
                                              uint32_t item, uint32_t target) {
    if (session == NULL) {
        return;
    }

    mano_message_item_action_request_t request;
    memset(&request, 0, sizeof(request));
    request.item = item;
    request.target = target;
    request.action = (uint8_t)kind;

    (void)mano_session_client_send(session, MANO_MSG_ITEM_ACTION, &request,
                                   sizeof(request));
}

void mano_session_commands_submit_item_create(
    mano_session_t *session, const mano_item_definition_t *entry) {
    if (session == NULL || entry == NULL) {
        return;
    }

    mano_message_item_record_t record;
    memset(&record, 0, sizeof(record));
    record.id = entry->id;
    record.scene = entry->where.scene;
    record.location_kind = (uint8_t)entry->where.kind;

    if (entry->name != NULL) {
        memcpy(record.name, entry->name,
               mano_text_length(entry->name, sizeof(record.name) - 1U));
    }

    if (entry->description != NULL) {
        memcpy(record.description, entry->description,
               mano_text_length(entry->description,
                                sizeof(record.description) - 1U));
    }

    (void)mano_session_client_send(session, MANO_MSG_ITEM_CREATE, &record,
                                   sizeof(record));
}

void mano_session_commands_submit_item_update(
    mano_session_t *session, const mano_item_definition_t *entry) {
    if (session == NULL || entry == NULL) {
        return;
    }

    mano_message_item_record_t record;
    memset(&record, 0, sizeof(record));
    record.id = entry->id;
    record.scene = entry->where.scene;
    record.location_kind = (uint8_t)entry->where.kind;

    if (entry->name != NULL) {
        memcpy(record.name, entry->name,
               mano_text_length(entry->name, sizeof(record.name) - 1U));
    }

    (void)mano_session_client_send(session, MANO_MSG_ITEM_UPDATE, &record,
                                   sizeof(record));
}

void mano_session_commands_submit_item_delete(mano_session_t *session,
                                              uint32_t id) {
    if (session == NULL) {
        return;
    }

    mano_message_item_delete_t message = {.id = id};

    (void)mano_session_client_send(session, MANO_MSG_ITEM_DELETE, &message,
                                   sizeof(message));
}
