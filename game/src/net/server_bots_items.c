#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/bot_item_outcome.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bots_call.h"
#include "manotete/game/net/server_bots_context.h"
#include "manotete/game/net/server_bots_private.h"

void mano_bot_apply_item_calls(mano_server_bots_t *controller,
                               mano_server_bot_t *bot,
                               mano_bot_action_t *action,
                               const mano_server_data_t *data) {
    mano_server_state_t *state = mano_server_bots_private_state(controller);

    if (state == NULL || data == NULL) {
        return;
    }

    for (size_t index = 0U; index < action->item_calls.count; ++index) {
        mano_bot_item_call_t *call = &action->item_calls.items[index];
        uint32_t target_id = 0U;
        char target_name[MANO_NET_NAME_CAPACITY] = {0};
        bool self = false;

        if (call->kind == MANO_ITEM_ACTION_GIVE) {
            target_id = mano_bot_item_resolve_target(
                &data->peers, mano_server_bots_private_list(controller),
                &data->roles, bot, call, target_name, sizeof(target_name),
                &self);

            if (!mano_bot_item_give_target_ready(action, call, bot->player_id,
                                                 target_id)) {
                continue;
            }

            if (self) {
                continue;
            }
        }

        if (call->kind == MANO_ITEM_ACTION_SEARCH) {
            mano_uint32_list_t before =
                mano_bot_item_floor_ids(&data->items, bot->info.scene);

            const mano_item_error_t error = mano_server_item_action(
                state, bot->player_id, MANO_ITEM_ACTION_SEARCH,
                (mano_item_action_request_t){0U, 0U});

            if (error != MANO_ITEM_ERROR_NONE) {
                mano_bot_item_set_error(action, call, error);
                free(before.items);
                continue;
            }

            const mano_item_definition_t *picked = NULL;

            for (size_t floor = 0U; floor < before.count && picked == NULL;
                 ++floor) {
                const mano_item_definition_t *entry =
                    mano_bot_item_find_definition(&data->items,
                                                  before.items[floor]);

                if (entry == NULL ||
                    entry->where.kind == MANO_ITEM_LOCATION_SCENE) {
                    continue;
                }

                picked = entry;
            }

            free(before.items);
            mano_bot_item_set_search_outcome(action, call, picked);
            continue;
        }

        const mano_item_error_t error = mano_server_item_action(
            state, bot->player_id, call->kind,
            (mano_item_action_request_t){call->item, target_id});

        if (error != MANO_ITEM_ERROR_NONE) {
            mano_bot_item_set_error(action, call, error);
            continue;
        }

        const mano_item_definition_t *entry =
            mano_bot_item_find_definition(&data->items, call->item);

        mano_bot_item_set_action_outcome(action, call, entry, target_name,
                                         strlen(target_name));
    }
}

void mano_bot_append_tool_traffic(mano_server_bot_t *bot,
                                  const mano_chat_tool_call_t *calls,
                                  size_t call_count,
                                  const mano_bot_action_t *action) {
    for (size_t index = 0U; index < call_count; ++index) {
        const mano_chat_tool_call_t *call = &calls[index];

        const char *arguments =
            call->arguments != NULL ? call->arguments : "{}";

        mano_bot_context_push(bot, MANO_BOT_ENTRY_KIND_TOOLCALL,
                              call->name != NULL ? call->name : "",
                              call->name != NULL ? strlen(call->name) : 0U,
                              arguments, strlen(arguments));

        const char *result = index < action->results.count &&
                                     action->results.items[index] != NULL
                                 ? action->results.items[index]
                                 : "";

        mano_bot_context_push(bot, MANO_BOT_ENTRY_KIND_TOOLRESULT, "", 0U,
                              result, strlen(result));
    }
}
