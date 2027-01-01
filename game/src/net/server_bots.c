#include "manotete/game/net/server_bots.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/core/text.h"
#include "manotete/engine/platform/file.h"
#include "manotete/game/net/bot_character_parser.h"
#include "manotete/game/net/bot_reply_transcript.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots_call.h"
#include "manotete/game/net/server_bots_private.h"
#include "manotete/game/net/server_bots_speech.h"
#include "manotete/game/net/server_bots_status.h"
#include "manotete/game/net/server_bots_sync.h"
#include "manotete/game/net/server_limits.h"
#include "manotete/game/net/server_ops.h"
#include "manotete/game/net/server_packet_io.h"
#include "manotete/game/net/server_play.h"
#include "manotete/game/net/server_roles.h"
#include "manotete/game/net/server_state_accessors.h"
#include "manotete/game/net/server_voice.h"

struct mano_server_bots {
    mano_server_bot_list_t bots;
    mano_server_data_t *data;
    mano_server_state_t *state;
    mano_task_pool_t *tasks;
    char *provider;
    char *model;
    char *key;
    uint32_t next_id;
};

bool mano_bot_in_room(uint8_t status) {
    return status == MANO_BOT_STATUS_JOINED ||
           status == MANO_BOT_STATUS_THINKING;
}

mano_server_data_t *
mano_server_bots_private_data(mano_server_bots_t *controller) {
    return controller != NULL ? controller->data : NULL;
}

void mano_server_bots_private_attach_state(mano_server_bots_t *controller,
                                           mano_server_state_t *state) {
    if (controller != NULL) {
        controller->state = state;
    }
}

mano_server_state_t *
mano_server_bots_private_state(const mano_server_bots_t *controller) {
    return controller != NULL ? controller->state : NULL;
}

mano_server_bot_list_t *
mano_server_bots_private_list(mano_server_bots_t *controller) {
    return controller != NULL ? &controller->bots : NULL;
}

void mano_server_bots_private_credentials(mano_server_bots_t *controller,
                                          const char **provider,
                                          const char **model,
                                          const char **key) {
    if (provider != NULL) {
        *provider = controller != NULL ? controller->provider : NULL;
    }

    if (model != NULL) {
        *model = controller != NULL ? controller->model : NULL;
    }

    if (key != NULL) {
        *key = controller != NULL ? controller->key : NULL;
    }
}

mano_task_pool_t *
mano_server_bots_private_tasks(mano_server_bots_t *controller) {
    return controller != NULL ? controller->tasks : NULL;
}

mano_server_bots_t *mano_server_bots_create(mano_server_data_t *data) {
    if (data == NULL) {
        return NULL;
    }

    mano_server_bots_t *controller = calloc(1U, sizeof(*controller));

    if (controller == NULL) {
        return NULL;
    }

    controller->data = data;
    controller->next_id = MANO_BOT_PLAYER_ID_BASE;

    if (mano_task_pool_create(2, &controller->tasks) != MANO_OK) {
        free(controller);
        return NULL;
    }

    return controller;
}

void mano_bot_reply_speech_destroy(mano_bot_reply_speech_t *speech) {
    if (speech == NULL) {
        return;
    }

    free(speech->text);
    memset(speech, 0, sizeof(*speech));
}

void mano_bot_presence_list_destroy(mano_bot_presence_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index].name);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void mano_server_bot_destroy(mano_server_bot_t *bot) {
    if (bot == NULL) {
        return;
    }

    mano_bot_call_result_destroy(bot->pending);
    bot->pending = NULL;

    for (size_t index = 0U; index < bot->expressions_count; ++index) {
        free(bot->expressions[index]);
    }

    free(bot->expressions);
    bot->expressions = NULL;
    bot->expressions_count = 0U;

    for (size_t index = 0U; index < bot->context.count; ++index) {
        free(bot->context.items[index].speaker);
        free(bot->context.items[index].text);
    }

    MANO_NET_LIST_DESTROY(&bot->context);

    mano_bot_message_list_destroy(&bot->messages);

    mano_net_str_clear(&bot->character_id);
    mano_net_str_clear(&bot->character_name);
    mano_net_str_clear(&bot->persona);
    mano_net_str_clear(&bot->background);
    mano_net_str_clear(&bot->memo);
    mano_net_str_clear(&bot->player_uuid);
    mano_bot_character_data_destroy(&bot->parsed);
}

void mano_server_bots_destroy(mano_server_bots_t *controller) {
    if (controller == NULL) {
        return;
    }

    mano_task_pool_destroy(controller->tasks);

    for (size_t index = 0U; index < controller->bots.count; ++index) {
        mano_bot_brain_detach(&controller->bots.items[index]);
        mano_server_bot_destroy(&controller->bots.items[index]);
    }

    MANO_NET_LIST_DESTROY(&controller->bots);
    free(controller->provider);
    free(controller->model);
    free(controller->key);
    free(controller);
}

uint32_t mano_server_bots_add(mano_server_bots_t *controller, size_t role_index,
                              uint32_t resource_peer) {
    if (controller == NULL ||
        controller->bots.count >= controller->data->capacity) {
        return 0U;
    }

    MANO_NET_LIST_PUSH(&controller->bots, (mano_server_bot_t){0});

    mano_server_bot_t *bot =
        &controller->bots.items[controller->bots.count - 1U];

    bot->player_id = controller->next_id++;
    bot->role_index = role_index;
    bot->has_role_index = role_index < controller->data->roles.count;
    bot->resource_peer = resource_peer;
    bot->status = MANO_BOT_STATUS_WAITINGSYNC;

    if (bot->has_role_index) {
        const mano_server_role_t *role =
            &controller->data->roles.items[role_index];

        bot->character_id = mano_net_str_dup(
            role->character_id,
            mano_text_length(role->character_id, sizeof(role->character_id)));

        bot->character_name = mano_net_str_dup(
            role->name, mano_text_length(role->name, sizeof(role->name)));

        memcpy(bot->color, role->color, sizeof(bot->color));
        bot->info = role->info;
    }

    bot->info.id = bot->player_id;
    bot->info.bot = 1U;
    bot->info.resource_owner = resource_peer;
    bot->next_call_ticks = mano_net_ticks() + MANO_BOT_CALL_INTERVAL_MS;
    return bot->player_id;
}

void mano_server_bots_remove(mano_server_bots_t *controller,
                             uint32_t player_id) {
    if (controller == NULL) {
        return;
    }

    for (size_t index = 0U; index < controller->bots.count; ++index) {
        if (controller->bots.items[index].player_id != player_id) {
            continue;
        }

        mano_server_bot_t *bot = &controller->bots.items[index];
        mano_server_state_t *state = mano_server_bots_private_state(controller);

        mano_bot_brain_detach(bot);
        mano_server_voice_forget_speaker(controller->data, player_id);
        mano_bot_reset_voice_wait(bot);

        if (state != NULL) {
            mano_bot_observe_leave(
                state, bot->character_name,
                bot->character_name != NULL ? strlen(bot->character_name) : 0U,
                player_id);
        }

        if (bot->has_role_index &&
            bot->role_index < controller->data->roles.count) {
            mano_server_role_t *role =
                &controller->data->roles.items[bot->role_index];

            if (role->holder == player_id) {
                role->holder = 0U;
            }
        }

        if (state != NULL) {
            mano_message_bot_state_t wire = mano_bot_state_of(bot);
            wire.status = MANO_BOT_STATUS_REMOVED;

            for (size_t peer_index = 0U;
                 peer_index < controller->data->peers.count; ++peer_index) {
                const mano_server_peer_t *peer =
                    &controller->data->peers.items[peer_index];

                if (peer->admin && peer->entered && peer->net_peer != NULL) {
                    (void)mano_server_packet_enqueue(peer->net_peer,
                                                     MANO_MSG_BOT_STATE, &wire,
                                                     sizeof(wire), true);
                }
            }
        }

        bot->status = MANO_BOT_STATUS_REMOVED;
        mano_server_bot_destroy(bot);
        MANO_NET_LIST_REMOVE_AT(&controller->bots, index);

        if (state != NULL) {
            mano_server_roles_broadcast(state);
            (void)mano_server_play_sync_room(state);
            mano_server_broadcast_room(state);
        }

        return;
    }
}

void mano_server_bots_drop_orphans(mano_server_bots_t *controller,
                                   uint32_t disconnected_peer) {
    if (controller == NULL || disconnected_peer == 0U) {
        return;
    }

    for (size_t index = 0U; index < controller->bots.count;) {
        if (controller->bots.items[index].resource_peer == disconnected_peer) {
            mano_server_bots_remove(controller,
                                    controller->bots.items[index].player_id);
        } else {
            ++index;
        }
    }
}

void mano_server_bots_update(mano_server_bots_t *controller) {
    if (controller == NULL) {
        return;
    }

    const uint64_t now = mano_net_ticks();

    for (size_t index = 0U; index < controller->bots.count; ++index) {
        mano_server_bot_t *bot = &controller->bots.items[index];

        if (bot->status == MANO_BOT_STATUS_WAITINGSYNC) {
            (void)mano_bot_enter(controller, bot);
        }

        mano_bot_speech_update(controller, bot);

        if (bot->status == MANO_BOT_STATUS_JOINED &&
            now >= bot->next_call_ticks && bot->voice_wait_count == 0U) {
            bot->status = MANO_BOT_STATUS_THINKING;
            (void)mano_bot_start_call(controller, bot);
        }
    }

    mano_bot_poll_calls(controller);
}

static void send_add_result(mano_server_data_t *data, uint32_t peer_id, bool ok,
                            uint8_t reason) {
    const mano_server_peer_t *peer = mano_server_peer_by_id(data, peer_id);

    if (peer == NULL || peer->net_peer == NULL) {
        return;
    }

    const mano_message_bot_result_t result = {
        .ok = ok ? 1U : 0U, .reason = reason, .padding = {0U, 0U}};

    (void)mano_server_packet_enqueue(peer->net_peer, MANO_MSG_BOT_RESULT,
                                     &result, sizeof(result), true);
}

void mano_server_handle_bot_add(mano_server_state_t *state, uint32_t peer_id,
                                const mano_message_claim_t *claim) {
    if (state == NULL || claim == NULL) {
        return;
    }

    mano_server_data_t *data = mano_server_state_data(state);
    const mano_server_peer_t *admin = mano_server_peer_by_id(data, peer_id);

    mano_server_bots_t *controller =
        data != NULL ? (mano_server_bots_t *)data->bots : NULL;

    if (controller == NULL || admin == NULL || !mano_holds_slot(admin)) {
        return;
    }

    if (!admin->admin) {
        send_add_result(data, peer_id, false, MANO_BOT_ADD_REASON_NOTADMIN);
        return;
    }

    if (!data->bots_allowed) {
        send_add_result(data, peer_id, false, MANO_BOT_ADD_REASON_NOTENABLED);
        return;
    }

    const char *provider = NULL;
    const char *model = NULL;
    const char *key = NULL;
    mano_server_bots_private_credentials(controller, &provider, &model, &key);

    if (provider == NULL || provider[0] == '\0' || model == NULL ||
        model[0] == '\0') {
        send_add_result(data, peer_id, false, MANO_BOT_ADD_REASON_NOCONFIG);
        return;
    }

    const mano_server_bot_list_t *bots = mano_server_bots_list(controller);

    if (mano_member_slots(&data->peers, bots->count) >= data->capacity) {
        send_add_result(data, peer_id, false, MANO_BOT_ADD_REASON_CAPACITY);
        return;
    }

    const size_t id_size =
        mano_text_length(claim->character_id, sizeof(claim->character_id));

    if (id_size == 0U) {
        send_add_result(data, peer_id, false,
                        MANO_BOT_ADD_REASON_CHARACTERUNAVAILABLE);

        return;
    }

    size_t role_index = SIZE_MAX;

    if (data->host_roles) {
        mano_server_role_t *role =
            mano_server_role_by_id(data, claim->character_id, id_size);

        if (role == NULL || (role->unique && role->holder != 0U)) {
            send_add_result(data, peer_id, false,
                            MANO_BOT_ADD_REASON_CHARACTERUNAVAILABLE);

            return;
        }

        role_index = (size_t)(role - data->roles.items);
    }

    const uint32_t bot_id =
        mano_server_bots_add(controller, role_index, peer_id);

    if (bot_id == 0U) {
        send_add_result(data, peer_id, false, MANO_BOT_ADD_REASON_CAPACITY);
        return;
    }

    mano_server_bot_t *bot = mano_server_bots_by_id(controller, bot_id);

    if (bot == NULL) {
        return;
    }

    const mano_text_result_t token = mano_file_random_token(24U);

    const char *token_text =
        token.status == MANO_OK && token.text != NULL ? token.text : "0000";

    const size_t uuid_size = strlen(token_text) + 4U;
    char *uuid_text = malloc(uuid_size + 1U);

    if (uuid_text != NULL) {
        snprintf(uuid_text, uuid_size + 1U, "bot-%s", token_text);
        bot->player_uuid = uuid_text;
    }

    free(token.text);

    if (data->host_roles) {
        mano_server_role_t *role = &data->roles.items[bot->role_index];
        mano_bot_take_role(controller, bot, role);
    } else {
        bot->character_id = mano_net_str_dup(claim->character_id, id_size);

        const size_t name_size = mano_text_length(
            claim->character_name, sizeof(claim->character_name));

        bot->character_name =
            mano_net_str_dup(claim->character_name, name_size);

        memcpy(bot->color, claim->color, sizeof(bot->color));
        bot->resource_peer = peer_id;
        mano_bot_publish_character(data, bot->character_id);
    }

    mano_bot_refresh_identity(bot);

    send_add_result(data, peer_id, true, MANO_BOT_ADD_REASON_NONE);
    mano_server_bot_announce(state, bot);

    mano_log_message_args(MANO_LOG_LEVEL_INFO, "logBotsAdded",
                          bot->character_name != NULL ? bot->character_name
                                                      : "");
}

void mano_server_handle_bot_list(mano_server_state_t *state, uint32_t peer_id) {
    if (state == NULL) {
        return;
    }

    const mano_server_peer_t *peer =
        mano_server_peer_by_id(mano_server_state_data(state), peer_id);

    if (peer != NULL && mano_holds_slot(peer) && peer->admin) {
        mano_server_bot_announce_list(state, peer_id);
    }
}

void mano_server_handle_bot_history(mano_server_state_t *state,
                                    uint32_t peer_id,
                                    const mano_message_bot_request_t *request) {
    if (state == NULL || request == NULL) {
        return;
    }

    const mano_server_peer_t *peer =
        mano_server_peer_by_id(mano_server_state_data(state), peer_id);

    if (peer != NULL && mano_holds_slot(peer) && peer->admin) {
        mano_server_bot_send_history(state, peer_id, request);
    }
}

mano_server_bot_list_t *mano_server_bots_list(mano_server_bots_t *controller) {
    return controller != NULL ? &controller->bots : NULL;
}

mano_server_bot_t *mano_server_bots_by_id(mano_server_bots_t *controller,
                                          uint32_t player_id) {
    if (controller == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < controller->bots.count; ++index) {
        if (controller->bots.items[index].player_id == player_id) {
            return &controller->bots.items[index];
        }
    }

    return NULL;
}
