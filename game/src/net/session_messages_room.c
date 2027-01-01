#include "manotete/game/net/session_messages_room.h"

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
#include "manotete/game/net/session_load_owned.h"
#include "manotete/game/net/session_private.h"
#include "manotete/game/net/session_room.h"
#include "manotete/game/net/session_scripts.h"
#include "manotete/game/play/presentation.h"
#include "manotete/game/play/room.h"

const char *mano_session_script_asset_path(const mano_session_t *session,
                                           const char *rel, size_t rel_size) {
    const mano_session_context_t *ctx =
        (const mano_session_context_t *)mano_session_context(
            (mano_session_t *)session);

    if (ctx == NULL || rel == NULL || rel_size == 0U) {
        return NULL;
    }

    for (size_t index = 0U; index < ctx->owned.count; ++index) {
        const mano_owned_resource_t *row = &ctx->owned.items[index];

        if (row->rel != NULL && row->path != NULL &&
            mano_net_text_equal(row->rel, strlen(row->rel), rel, rel_size)) {
            return row->path;
        }
    }

    return NULL;
}

void mano_session_apply_roles_message(mano_session_t *session, const void *data,
                                      size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_roles_t *message = (const mano_message_roles_t *)data;
    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    const uint32_t count =
        message->count < MANO_MAX_ROLES ? message->count : MANO_MAX_ROLES;

    ctx->room->capacity = count;
}

void mano_session_apply_welcome(mano_session_t *session, const void *data,
                                size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_welcome_t *welcome =
        (const mano_message_welcome_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->room == NULL) {
        return;
    }

    ctx->welcome_received = true;
    ctx->room->self_id = welcome->player_id;
    ctx->room->capacity = welcome->capacity;
    ctx->room->voice_synthesis = welcome->voice_synthesis != 0U;
    ctx->room->voice_translation = welcome->voice_translation != 0U;
    ctx->room->admin_logged = false;
    ctx->has_thumbnail_hash = welcome->has_thumbnail != 0U;
    memcpy(ctx->thumbnail_hash, welcome->thumbnail, MANO_HASH_SIZE);

    (void)mano_net_str_set(
        &ctx->room->room_name, welcome->room_name,
        mano_text_length(welcome->room_name, sizeof(welcome->room_name)));

    (void)mano_net_str_set(
        &ctx->room->map_id, welcome->map_id,
        mano_text_length(welcome->map_id, sizeof(welcome->map_id)));

    (void)mano_net_str_set(
        &ctx->room->map_name, welcome->map_name,
        mano_text_length(welcome->map_name, sizeof(welcome->map_name)));
}

void mano_session_apply_reject(mano_session_t *session, const void *data,
                               size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_reject_t *reject = (const mano_message_reject_t *)data;

    const size_t reason_size =
        mano_text_length(reject->reason, sizeof(reject->reason));

    mano_session_room_set_error(session, reject->reason, reason_size);
}

void mano_session_apply_room_closed(mano_session_t *session, const void *data,
                                    size_t size) {
    if (session == NULL) {
        return;
    }

    const char *reason = "roomClosed";
    size_t reason_size = sizeof("roomClosed") - 1U;

    if (data != NULL && size >= sizeof(mano_message_room_closed_t)) {
        const mano_message_room_closed_t *closed =
            (const mano_message_room_closed_t *)data;

        const size_t text_size =
            mano_text_length(closed->reason, sizeof(closed->reason));

        if (text_size > 0U) {
            reason = closed->reason;
            reason_size = text_size;
        }
    }

    mano_session_room_set_error(session, reason, reason_size);
}

void mano_session_apply_room_state_packet(mano_session_t *session,
                                          const void *data, size_t size) {
    if (session == NULL || data == NULL) {
        return;
    }

    mano_message_room_state_t state;
    memset(&state, 0, sizeof(state));

    if (mano_protocol_wire_decode_room_state((const uint8_t *)data, size,
                                             &state) != MANO_OK) {
        return;
    }

    mano_session_room_apply_state(session, &state);
}

void mano_session_apply_enter_accepted(mano_session_t *session,
                                       const void *data, size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_enter_accepted_t *accepted =
        (const mano_message_enter_accepted_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->room == NULL) {
        return;
    }

    ctx->enter_accepted = true;
    ctx->room->self_id = accepted->player_id;
    ctx->room->has_listener_scene = true;
    ctx->room->listener_scene = accepted->scene;
    mano_session_private_set_stage(session, MANO_SESSION_STAGE_PLAYING);
    ctx->waiting_reason = (uint8_t)MANO_ACCEPT_WAIT_NONE;
}

void mano_session_apply_wait_status(mano_session_t *session, const void *data,
                                    size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_wait_status_t *status =
        (const mano_message_wait_status_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    ctx->wait_status_received = true;
    ctx->waiting_reason = (uint8_t)status->reason;
    ctx->wait_player = status->player;
    ctx->wait_missing = status->missing;
}

void mano_session_apply_chat(mano_session_t *session, uint32_t type,
                             const void *data, size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->room == NULL) {
        return;
    }

    if (type == MANO_MSG_CHAT) {
        const mano_message_chat_t *chat = (const mano_message_chat_t *)data;
        char text[MANO_NET_CHAT_CAPACITY];
        memcpy(text, chat->text, sizeof(text));

        (void)mano_session_room_repair_text(session, chat->speaker, text,
                                            sizeof(text));

        (void)mano_play_room_handle_chat(
            ctx->room, chat->speaker, text,
            mano_text_length(text, sizeof(text) - 1U), chat->utterance,
            chat->preset_voiced != 0U);
    } else if (type == MANO_MSG_BROADCAST) {
        const mano_message_broadcast_t *broadcast =
            (const mano_message_broadcast_t *)data;

        (void)mano_play_room_handle_broadcast(
            ctx->room, broadcast->text,
            mano_text_length(broadcast->text, sizeof(broadcast->text)));
    }
}

void mano_session_apply_cooldown(mano_session_t *session, const void *data,
                                 size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_cooldown_t *cooldown =
        (const mano_message_cooldown_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    if (cooldown->scene >= 0 && (size_t)cooldown->scene < MANO_MAX_SCENES) {
        ctx->room->cooldown_until[cooldown->scene] =
            mano_net_ticks() + cooldown->remaining_ms;
    }

    for (size_t index = 0U; index < ctx->cooldowns.count; ++index) {
        if (ctx->cooldowns.items[index].scene == cooldown->scene) {
            ctx->cooldowns.items[index].remaining_ms = cooldown->remaining_ms;
            return;
        }
    }

    MANO_NET_LIST_PUSH(&ctx->cooldowns, *cooldown);
}

void mano_session_apply_cooldown_batch(mano_session_t *session,
                                       const void *data, size_t size) {
    if (session == NULL || data == NULL) {
        return;
    }

    mano_cooldown_list_t batch;
    memset(&batch, 0, sizeof(batch));

    if (mano_protocol_wire_decode_cooldown_batch((const uint8_t *)data, size,
                                                 &batch) != MANO_OK) {
        return;
    }

    for (size_t index = 0U; index < batch.count; ++index) {
        const uint8_t *entry = (const uint8_t *)&batch.items[index];

        mano_session_apply_cooldown(session, entry,
                                    sizeof(mano_message_cooldown_t));
    }

    MANO_NET_LIST_DESTROY(&batch);
}

void mano_session_apply_script_state(mano_session_t *session, const void *data,
                                     size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_script_state_t *state =
        (const mano_message_script_state_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->room == NULL) {
        return;
    }

    (void)mano_net_str_set(&ctx->script_playing_name, state->name,
                           mano_text_length(state->name, sizeof(state->name)));

    ctx->script_playing = state->active != 0U;

    (void)mano_play_room_apply_script_state(
        ctx->room, state->active != 0U, state->name,
        mano_text_length(state->name, sizeof(state->name)), state->total_lines);
}

void mano_session_apply_script_line(mano_session_t *session, const void *data,
                                    size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_script_line_t *line =
        (const mano_message_script_line_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL || ctx->room == NULL) {
        return;
    }

    mano_play_script_line_t staged;
    memset(&staged, 0, sizeof(staged));
    staged.line = line->line;
    staged.total_lines = line->total_lines;
    staged.utterance = line->utterance;
    staged.voiced = line->voiced != 0U;
    staged.preset_voiced = line->preset_voiced != 0U;
    staged.echo = line->echo != 0U;

    staged.background = mano_net_str_dup(
        line->background,
        mano_text_length(line->background, sizeof(line->background)));

    staged.name = mano_net_str_dup(
        line->name, mano_text_length(line->name, sizeof(line->name)));

    staged.text = mano_net_str_dup(
        line->text, mano_text_length(line->text, sizeof(line->text)));

    memcpy(staged.color, line->color, sizeof(staged.color));

    staged.actors.count = line->actor_count <= MANO_MAX_SCRIPT_ACTORS
                              ? line->actor_count
                              : MANO_MAX_SCRIPT_ACTORS;

    (void)mano_play_room_apply_script_line(ctx->room, &staged);
    free(staged.background);
    free(staged.name);
    free(staged.text);
}

void mano_session_apply_script_list(mano_session_t *session, const void *data,
                                    size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_script_list_t *list =
        (const mano_message_script_list_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    free(ctx->room_scripts);
    ctx->room_scripts = NULL;
    ctx->room_scripts_count = 0U;

    const uint32_t count = list->count <= MANO_MAX_ROOM_SCRIPTS
                               ? list->count
                               : MANO_MAX_ROOM_SCRIPTS;

    ctx->room_scripts =
        calloc(count > 0U ? count : 1U, sizeof(*ctx->room_scripts));

    if (ctx->room_scripts == NULL) {
        return;
    }

    ctx->room_scripts_count = count;

    for (uint32_t index = 0U; index < count; ++index) {
        ctx->room_scripts[index] = list->scripts[index];
    }
}

void mano_session_apply_script_result(mano_session_t *session, const void *data,
                                      size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_script_result_t *result =
        (const mano_message_script_result_t *)data;

    mano_session_context_t *ctx = mano_session_context(session);

    if (ctx == NULL) {
        return;
    }

    const char *key = result->ok != 0U
                          ? "playScriptUploadOk"
                          : mano_session_script_error_key(result->reason);

    (void)mano_net_str_set(&ctx->script_feedback_key, key, strlen(key));
    ctx->script_feedback_seq++;
}

void mano_session_apply_global_music(mano_session_t *session, const void *data,
                                     size_t size) {
    (void)size;

    if (session == NULL || data == NULL) {
        return;
    }

    const mano_message_global_music_t *music =
        (const mano_message_global_music_t *)data;

    mano_session_room_apply_music(session, music->index);
}
