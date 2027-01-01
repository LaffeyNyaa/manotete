#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/protocol.h"
#include "manotete/game/net/roles.h"
#include "manotete/game/net/session.h"
#include "manotete/game/net/session_bots.h"
#include "manotete/game/net/session_commands.h"
#include "manotete/game/net/session_items.h"
#include "manotete/game/net/session_scripts.h"
#include "manotete/game/net/session_voice.h"

static const mano_session_context_t *
mano_session_forward_ctx(const mano_session_t *session) {
    return session != NULL
               ? (const mano_session_context_t *)mano_session_context(
                     (mano_session_t *)session)
               : NULL;
}

static void mano_session_forward_text_list(const char **items, size_t count,
                                           mano_play_text_list_t *out) {
    if (out == NULL) {
        return;
    }

    out->count = 0U;

    if (items == NULL) {
        return;
    }

    MANO_NET_LIST_RESERVE(out, count);

    for (size_t index = 0U; index < count; ++index) {
        if (items[index] != NULL) {
            char *copy = mano_net_str_dup(items[index], strlen(items[index]));

            if (copy != NULL) {
                MANO_NET_LIST_PUSH(out, copy);
            }
        }
    }
}

bool mano_session_admin_available(const mano_session_t *session) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);

    return ctx != NULL && ctx->admin_password != NULL &&
           ctx->admin_password[0] != '\0';
}

bool mano_session_bots_enabled(const mano_session_t *session) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);
    return ctx != NULL && ctx->bots_allowed && ctx->bots_enabled;
}

bool mano_session_uses_host_roles(const mano_session_t *session) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);
    return ctx != NULL && ctx->host_roles;
}

bool mano_session_can_use_items(const mano_session_t *session) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);
    return ctx != NULL && ctx->enter_accepted && !ctx->room->observer;
}

bool mano_session_history_voice_available(const mano_session_t *session,
                                          uint32_t utterance) {
    return session != NULL && mano_session_voice_available(session, utterance);
}

void mano_session_play_history_voice(mano_session_t *session,
                                     uint32_t utterance) {
    if (session != NULL) {
        mano_session_voice_play(session, utterance);
    }
}

void mano_session_stop_history_voice(mano_session_t *session) {
    if (session != NULL) {
        mano_session_voice_stop(session);
    }
}

bool mano_session_history_voice_playing(const mano_session_t *session) {
    return session != NULL && mano_session_voice_playing(session);
}

void mano_session_submit_chat(mano_session_t *session, const char *text,
                              size_t text_size, mano_tts_tone_t tone) {
    if (session != NULL) {
        mano_session_commands_submit_chat(session, text, text_size, tone);
    }
}

void mano_session_submit_move(mano_session_t *session, int scene) {
    if (session != NULL) {
        mano_session_commands_send_move(session, (int32_t)scene);
    }
}

void mano_session_submit_stand(mano_session_t *session, uint32_t target) {
    if (session != NULL) {
        mano_session_commands_send_stand(session, target);
    }
}

void mano_session_submit_expression(mano_session_t *session, uint32_t index) {
    if (session != NULL) {
        mano_session_commands_send_expression(session, index);
    }
}

void mano_session_submit_teleport(mano_session_t *session, uint32_t target) {
    if (session != NULL) {
        mano_session_commands_send_teleport(session, target);
    }
}

void mano_session_submit_preset(mano_session_t *session, size_t index) {
    // Preset voice selection is applied locally by the voice preparation
    // component; the network protocol carries no dedicated preset message.
    (void)session;
    (void)index;
}

void mano_session_submit_admin_login(mano_session_t *session,
                                     const char *password,
                                     size_t password_size) {
    if (session != NULL) {
        mano_session_commands_send_admin_login(session, password,
                                               password_size);
    }
}

void mano_session_submit_kick(mano_session_t *session, uint32_t target) {
    if (session != NULL) {
        mano_session_commands_send_kick(session, target);
    }
}

void mano_session_send_bot_list_request(mano_session_t *session) {
    if (session == NULL) {
        return;
    }

    mano_message_bot_request_t request;
    memset(&request, 0, sizeof(request));

    (void)mano_session_client_send(session, MANO_MSG_BOT_LIST_REQUEST, &request,
                                   sizeof(request));
}

void mano_session_send_bot_add(mano_session_t *session, uint32_t role_id) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    mano_message_claim_t claim;
    memset(&claim, 0, sizeof(claim));

    if (role_id != 0U) {
        snprintf(claim.character_id, sizeof(claim.character_id), "%u",
                 (unsigned)role_id);
    } else {
        claim = mano_roles_claim_of(&ctx->claim);
    }

    (void)mano_session_client_send(session, MANO_MSG_BOT_ADD, &claim,
                                   sizeof(claim));
}

void mano_session_send_bot_history_request(
    mano_session_t *session, const mano_play_bot_history_ref_t *request) {
    if (session == NULL || request == NULL) {
        return;
    }

    mano_message_bot_request_t message;
    memset(&message, 0, sizeof(message));
    message.player_id = request->player_id;
    message.before_ordinal = request->ordinal;
    message.count = 20U;

    (void)mano_session_client_send(session, MANO_MSG_BOT_HISTORY_REQUEST,
                                   &message, sizeof(message));
}

void mano_session_set_bot_offer_pending(mano_session_t *session,
                                        uint32_t role_id) {
    if (session == NULL) {
        return;
    }

    mano_session_context_t *ctx = mano_session_context(session);
    char id[32];
    const int written = snprintf(id, sizeof(id), "%u", (unsigned)role_id);

    if (written <= 0) {
        return;
    }

    (void)mano_net_str_set(&ctx->bot_offer_pending, id,
                           mano_text_length(id, sizeof(id)));

    mano_session_bot_offer_character(session);
}

bool mano_session_script_available(const mano_session_t *session) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);
    return ctx != NULL && ctx->enter_accepted && !ctx->room->observer;
}

void mano_session_script_library(const mano_session_t *session,
                                 mano_play_text_list_t *out) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);

    if (ctx == NULL) {
        return;
    }

    mano_session_forward_text_list((const char **)ctx->script_library,
                                   ctx->script_library_count, out);
}

void mano_session_script_added(const mano_session_t *session,
                               mano_play_script_entry_list_t *out) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);

    if (ctx == NULL || out == NULL) {
        return;
    }

    out->count = 0U;
    MANO_NET_LIST_RESERVE(out, ctx->room_scripts_count);

    for (size_t index = 0U; index < ctx->room_scripts_count; ++index) {
        const mano_message_script_entry_t *src = &ctx->room_scripts[index];
        const size_t name_size = mano_text_length(src->name, sizeof(src->name));

        if (name_size == 0U) {
            continue;
        }

        mano_play_script_entry_t entry;
        memset(&entry, 0, sizeof(entry));
        entry.name = mano_net_str_dup(src->name, name_size);

        if (entry.name == NULL) {
            continue;
        }

        entry.scenes = src->scenes;
        entry.lines = src->lines;
        entry.added = true;
        entry.uploading = src->uploading != 0U;
        entry.published = src->published != 0U;
        entry.synced = src->synced != 0U;
        MANO_NET_LIST_PUSH(out, entry);
    }
}

void mano_session_script_teleport_scenes(const mano_session_t *session,
                                         mano_play_text_list_t *out) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);

    if (ctx == NULL) {
        return;
    }

    mano_session_forward_text_list((const char **)ctx->script_teleport_scenes,
                                   ctx->script_teleport_scenes_count, out);
}

bool mano_session_script_playing(const mano_session_t *session) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);
    return ctx != NULL && ctx->script_playing;
}

mano_text_result_t
mano_session_script_playing_name(const mano_session_t *session) {
    mano_text_result_t result = {MANO_ERR_STATE, NULL};
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);

    if (ctx == NULL || ctx->script_playing_name == NULL) {
        return result;
    }

    result.text = mano_net_str_dup(ctx->script_playing_name,
                                   strlen(ctx->script_playing_name));

    if (result.text != NULL) {
        result.status = MANO_OK;
    } else {
        result.status = MANO_ERR_ALLOC;
    }

    return result;
}

void mano_session_submit_script_add(mano_session_t *session, const char *name,
                                    size_t name_size) {
    if (session != NULL) {
        mano_session_scripts_submit_add(session, name, name_size);
    }
}

void mano_session_submit_script_remove(mano_session_t *session,
                                       const char *name, size_t name_size) {
    if (session != NULL) {
        mano_session_scripts_submit_remove(session, name, name_size);
    }
}

void mano_session_submit_script_play(mano_session_t *session, const char *name,
                                     size_t name_size, bool has_teleport_scene,
                                     int teleport_scene) {
    if (session != NULL) {
        mano_session_scripts_submit_play(session, name, name_size,
                                         has_teleport_scene,
                                         (int32_t)teleport_scene);
    }
}

void mano_session_submit_script_stop(mano_session_t *session) {
    if (session != NULL) {
        mano_session_scripts_submit_stop(session);
    }
}

uint64_t
mano_session_script_feedback_generation(const mano_session_t *session) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);
    return ctx != NULL ? ctx->script_feedback_seq : 0ULL;
}

mano_text_result_t
mano_session_script_feedback_text(const mano_session_t *session) {
    mano_text_result_t result = {MANO_ERR_STATE, NULL};
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);

    if (ctx == NULL || ctx->script_feedback_key == NULL) {
        return result;
    }

    result.text = mano_net_str_dup(ctx->script_feedback_key,
                                   strlen(ctx->script_feedback_key));

    if (result.text != NULL) {
        result.status = MANO_OK;
    } else {
        result.status = MANO_ERR_ALLOC;
    }

    return result;
}

void mano_session_submit_item_action(mano_session_t *session,
                                     mano_item_action_kind_t kind,
                                     uint32_t item, uint32_t target) {
    if (session != NULL) {
        mano_session_commands_submit_item_action(session, kind, item, target);
    }
}

void mano_session_submit_item_create(mano_session_t *session,
                                     const mano_item_definition_t *entry) {
    if (session != NULL) {
        mano_session_commands_submit_item_create(session, entry);
    }
}

void mano_session_submit_item_update(mano_session_t *session,
                                     const mano_item_definition_t *entry) {
    if (session != NULL) {
        mano_session_commands_submit_item_update(session, entry);
    }
}

void mano_session_submit_item_delete(mano_session_t *session, uint32_t id) {
    if (session != NULL) {
        mano_session_commands_submit_item_delete(session, id);
    }
}

void mano_session_submit_item_image(mano_session_t *session,
                                    const char *source_path,
                                    size_t source_path_size) {
    if (session != NULL) {
        mano_session_items_submit_image(session, source_path, source_path_size);
    }
}

mano_item_image_upload_t
mano_session_item_image_result(const mano_session_t *session) {
    mano_item_image_upload_t result;
    memset(&result, 0, sizeof(result));
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);

    if (ctx == NULL) {
        return result;
    }

    result.sequence = ctx->item_image_result_seq;
    result.ok = ctx->item_image_source_ok;

    memcpy(result.hash.bytes, ctx->item_image_result_hash,
           sizeof(result.hash.bytes));

    result.size = ctx->item_image_result_size;

    if (ctx->item_image_result_path != NULL) {
        result.rel = mano_net_str_dup(ctx->item_image_result_path,
                                      strlen(ctx->item_image_result_path));
    }

    return result;
}

bool mano_session_item_sync_pending(const mano_session_t *session) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);
    return ctx != NULL && ctx->item_sync_pending;
}

bool mano_session_item_image_pending(const mano_session_t *session) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);
    return ctx != NULL && ctx->item_image_pending;
}

mano_item_admin_result_t
mano_session_item_result(const mano_session_t *session) {
    mano_item_admin_result_t result;
    memset(&result, 0, sizeof(result));
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);

    if (ctx == NULL) {
        return result;
    }

    result.sequence = ctx->item_feedback_seq;
    result.ok = ctx->item_feedback_ok;
    result.action = (mano_item_admin_action_t)ctx->item_admin_result_action;
    result.item_id = ctx->item_admin_result_id;

    if (ctx->item_feedback_key != NULL) {
        result.reason_key = mano_net_str_dup(ctx->item_feedback_key,
                                             strlen(ctx->item_feedback_key));
    }

    return result;
}

uint64_t mano_session_item_feedback_generation(const mano_session_t *session) {
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);
    return ctx != NULL ? ctx->item_feedback_seq : 0ULL;
}

mano_text_result_t
mano_session_item_feedback_text(const mano_session_t *session) {
    mano_text_result_t result = {MANO_ERR_STATE, NULL};
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);

    if (ctx == NULL || ctx->item_feedback_key == NULL) {
        return result;
    }

    result.text = mano_net_str_dup(ctx->item_feedback_key,
                                   strlen(ctx->item_feedback_key));

    if (result.text != NULL) {
        result.status = MANO_OK;
    } else {
        result.status = MANO_ERR_ALLOC;
    }

    return result;
}

mano_text_result_t
mano_session_item_image_path(const mano_session_t *session,
                             const uint8_t hash[MANO_ITEM_HASH_SIZE]) {
    mano_text_result_t result = {MANO_ERR_NOT_FOUND, NULL};
    const mano_session_context_t *ctx = mano_session_forward_ctx(session);

    if (ctx == NULL || hash == NULL) {
        return result;
    }

    for (size_t index = 0U; index < ctx->offer_done.count; ++index) {
        const mano_offer_job_t *job = &ctx->offer_done.items[index];

        if (job->ok && memcmp(job->hash, hash, MANO_ITEM_HASH_SIZE) == 0 &&
            job->path != NULL) {
            result.text = mano_net_str_dup(job->path, strlen(job->path));
            result.status = result.text != NULL ? MANO_OK : MANO_ERR_ALLOC;
            return result;
        }
    }

    return result;
}
