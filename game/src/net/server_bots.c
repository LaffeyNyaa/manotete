#include "manotete/game/net/server_bots.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/bot_character_parser.h"
#include "manotete/game/net/bot_reply_transcript.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots_call.h"
#include "manotete/game/net/server_bots_private.h"
#include "manotete/game/net/server_bots_status.h"

struct mano_server_bots {
    mano_server_bot_list_t bots;
    mano_server_data_t *data;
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
    return controller;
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

    mano_net_str_list_destroy(bot->messages.items, bot->messages.count);
    bot->messages.items = NULL;
    bot->messages.count = 0U;
    bot->messages.capacity = 0U;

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
    bot->has_role_index = true;
    bot->resource_peer = resource_peer;
    bot->status = MANO_BOT_STATUS_WAITINGSYNC;

    if (role_index < controller->data->roles.count) {
        const mano_server_role_t *role =
            &controller->data->roles.items[role_index];

        bot->character_id = mano_net_str_dup(
            role->character_id,
            strnlen(role->character_id, sizeof(role->character_id)));

        bot->character_name = mano_net_str_dup(
            role->name, strnlen(role->name, sizeof(role->name)));

        memcpy(bot->color, role->color, sizeof(bot->color));
        bot->info = role->info;
    }

    bot->info.id = bot->player_id;
    bot->info.bot = 1U;
    bot->next_call_ticks = mano_net_ticks() + MANO_BOT_CALL_INTERVAL_MS;
    return bot->player_id;
}

void mano_server_bots_remove(mano_server_bots_t *controller,
                             uint32_t player_id) {
    if (controller == NULL) {
        return;
    }

    for (size_t index = 0U; index < controller->bots.count; ++index) {
        if (controller->bots.items[index].player_id == player_id) {
            mano_bot_brain_detach(&controller->bots.items[index]);
            controller->bots.items[index].status = MANO_BOT_STATUS_REMOVED;
            mano_server_bot_destroy(&controller->bots.items[index]);
            MANO_NET_LIST_REMOVE_AT(&controller->bots, index);
            return;
        }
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

        if (bot->status == MANO_BOT_STATUS_WAITINGSYNC &&
            now >= bot->voice_wait_after_ticks) {
            bot->status = MANO_BOT_STATUS_JOINED;
            bot->info.in_game = 1U;
        }

        if (bot->status == MANO_BOT_STATUS_JOINED &&
            now >= bot->next_call_ticks && bot->voice_wait_count == 0U) {
            bot->status = MANO_BOT_STATUS_THINKING;
            (void)mano_bot_start_call(controller, bot);
        }
    }

    mano_bot_poll_calls(controller);

    mano_bot_cap_unfolded(
        controller->bots.count > 0U ? &controller->bots.items[0] : NULL);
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
