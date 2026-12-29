#include "manotete/game/net/tool_call_applier.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/text/utf8.h"

mano_bot_action_t
mano_tool_call_apply(const mano_chat_tool_call_list_t *calls,
                     const mano_map_t *map, int32_t scene,
                     const mano_bot_repertoire_t *repertoire) {
    (void)map;
    (void)scene;
    (void)repertoire;
    mano_bot_action_t action;
    memset(&action, 0, sizeof(action));

    if (calls == NULL) {
        return action;
    }

    for (size_t index = 0U; index < calls->count; ++index) {
        const mano_chat_tool_call_t *call = &calls->items[index];
        const char *name = call->name != NULL ? call->name : "";
        const char *args = call->arguments != NULL ? call->arguments : "";
        const size_t args_size = strlen(args);
        char *value = NULL;
        uint32_t number = 0U;
        mano_bot_tool_result_kind_t kind = MANO_BOT_TOOL_RESULT_UNKNOWN_TOOL;

        if (strcmp(name, "do_nothing") == 0) {
            action.noop = true;
            kind = MANO_BOT_TOOL_RESULT_NOTHING;
        } else if (strcmp(name, "move_scene") == 0) {
            value = mano_bot_tool_argument(args, args_size, "scene", 5U);

            kind = value != NULL ? MANO_BOT_TOOL_RESULT_MOVED
                                 : MANO_BOT_TOOL_RESULT_UNKNOWN_SCENE;
        } else if (strcmp(name, "set_expression") == 0) {
            value = mano_bot_tool_argument(args, args_size, "expression", 10U);

            kind = value != NULL ? MANO_BOT_TOOL_RESULT_EXPRESSION_SET
                                 : MANO_BOT_TOOL_RESULT_UNKNOWN_EXPRESSION;
        } else if (strcmp(name, "set_delivery_tone") == 0) {
            value = mano_bot_tool_argument(args, args_size, "tone", 4U);
            action.tone_set = true;

            action.tone = mano_bot_tone_from_token(
                value, value != NULL ? strlen(value) : 0U);

            kind = MANO_BOT_TOOL_RESULT_TONE_SET;
        } else if (strcmp(name, "set_memo") == 0) {
            value = mano_bot_tool_argument(args, args_size, "memo", 4U);
            action.memo_set = true;

            char *clipped =
                value != NULL
                    ? mano_net_str_dup(
                          value, mano_text_utf8_prefix_length(
                                     value, strlen(value), MANO_BOT_MEMO_BYTES))
                    : NULL;

            free(value);
            value = clipped;
            kind = MANO_BOT_TOOL_RESULT_MEMO_SET;
        } else if (strcmp(name, "speak_preset") == 0) {
            value = mano_bot_tool_argument(args, args_size, "name", 4U);
            kind = MANO_BOT_TOOL_RESULT_PRESET_SPOKEN;
        } else if (strcmp(name, "item_search") == 0 ||
                   strcmp(name, "item_action") == 0) {
            kind = strcmp(name, "item_search") == 0
                       ? MANO_BOT_TOOL_RESULT_ITEM_SEARCH
                       : MANO_BOT_TOOL_RESULT_ITEM_SHOW;

            if (strcmp(name, "item_action") == 0) {
                mano_bot_item_call_t item_call;
                memset(&item_call, 0, sizeof(item_call));
                item_call.kind = MANO_ITEM_ACTION_SHOW;
                item_call.result_index = index;

                item_call.target =
                    mano_bot_tool_argument(args, args_size, "target", 6U);

                if (mano_bot_tool_uint_argument(args, args_size, "id", 2U,
                                                &number)) {
                    item_call.item = number;
                }

                MANO_NET_LIST_PUSH(&action.item_calls, item_call);
            }
        }

        char *rendered = NULL;

        if (value != NULL) {
            rendered = mano_net_str_dup(value, strlen(value));
        } else if (kind == MANO_BOT_TOOL_RESULT_UNKNOWN_TOOL) {
            rendered = mano_net_str_dup("Unknown tool", 12U);
        } else {
            rendered = mano_net_str_dup("ok", 2U);
        }

        MANO_NET_LIST_PUSH(&action.results, rendered);
        MANO_NET_LIST_PUSH(&action.result_kinds, kind);

        MANO_NET_LIST_PUSH(&action.result_params,
                           value != NULL
                               ? mano_net_str_dup(value, strlen(value))
                               : mano_net_str_dup("", 0U));

        MANO_NET_LIST_PUSH(&action.result_targets, mano_net_str_dup("", 0U));

        if (kind == MANO_BOT_TOOL_RESULT_MEMO_SET) {
            free(action.memo);
            action.memo = value;
            value = NULL;
        } else {
            free(value);
        }
    }

    return action;
}
