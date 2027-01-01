#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/online/chat.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"

static void destroy_string_list(mano_bot_string_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void mano_bot_action_destroy(mano_bot_action_t *action) {
    if (action == NULL) {
        return;
    }

    free(action->speech);
    free(action->memo);

    for (size_t index = 0U; index < action->item_calls.count; ++index) {
        free(action->item_calls.items[index].target);
    }

    free(action->item_calls.items);
    destroy_string_list(&action->results);
    free(action->result_kinds.items);
    destroy_string_list(&action->result_params);
    destroy_string_list(&action->result_targets);
    memset(action, 0, sizeof(*action));
}

void mano_bot_repertoire_destroy(mano_bot_repertoire_t *repertoire) {
    if (repertoire == NULL) {
        return;
    }

    destroy_string_list(&repertoire->expressions);
    destroy_string_list(&repertoire->presets);
    memset(repertoire, 0, sizeof(*repertoire));
}

void mano_bot_situation_destroy(mano_bot_situation_t *situation) {
    if (situation == NULL) {
        return;
    }

    free(situation->scene_name);
    free(situation->expression);
    free(situation->tone);
    free(situation->memo);
    destroy_string_list(&situation->present_names);
    destroy_string_list(&situation->adjacent_names);
    destroy_string_list(&situation->held_items);
    destroy_string_list(&situation->floor_items);
    memset(situation, 0, sizeof(*situation));
}

void mano_bot_content_cleaning_destroy(mano_bot_content_cleaning_t *cleaning) {
    if (cleaning == NULL) {
        return;
    }

    free(cleaning->text);
    memset(cleaning, 0, sizeof(*cleaning));
}

static void destroy_message(mano_bot_message_t *message) {
    free(message->content);
    free(message->tool_call_id);
    mano_chat_tool_call_list_destroy(&message->tool_calls);
}

void mano_bot_message_list_destroy(mano_bot_message_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        destroy_message(&list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static mano_status_t message_list_reserve(mano_bot_message_list_t *list,
                                          size_t needed) {
    if (needed <= list->capacity) {
        return MANO_OK;
    }

    size_t next = list->capacity == 0U ? 8U : list->capacity;

    while (next < needed) {
        next *= 2U;
    }

    mano_bot_message_t *grown =
        realloc(list->items, next * sizeof(*list->items));

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    list->items = grown;
    list->capacity = next;
    return MANO_OK;
}

static const char *role_name(mano_bot_role_t role) {
    switch (role) {
    case MANO_BOT_ROLE_SYSTEM:
        return "system";
    case MANO_BOT_ROLE_USER:
        return "user";
    case MANO_BOT_ROLE_ASSISTANT:
        return "assistant";
    case MANO_BOT_ROLE_TOOL:
        return "tool";
    default:
        return "user";
    }
}

const char *mano_bot_role_text(uint8_t role) {
    return role_name((mano_bot_role_t)role);
}

mano_status_t
mano_bot_message_list_push(mano_bot_message_list_t *list, mano_bot_role_t role,
                           const char *content, size_t content_size,
                           const char *tool_call_id, size_t tool_call_id_size) {
    if (list == NULL ||
        message_list_reserve(list, list->count + 1U) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    char *content_copy = mano_net_str_dup(content != NULL ? content : "",
                                          content != NULL ? content_size : 0U);

    char *id_copy = tool_call_id != NULL
                        ? mano_net_str_dup(tool_call_id, tool_call_id_size)
                        : NULL;

    if (content_copy == NULL || (tool_call_id != NULL && id_copy == NULL)) {
        free(content_copy);
        free(id_copy);
        return MANO_ERR_ALLOC;
    }

    list->items[list->count++] =
        (mano_bot_message_t){(uint8_t)role, content_copy, id_copy, {0}};

    return MANO_OK;
}

mano_status_t mano_bot_message_list_push_calls(
    mano_bot_message_list_t *list, const char *content, size_t content_size,
    const mano_chat_tool_call_t *calls, size_t call_count) {
    if (list == NULL ||
        message_list_reserve(list, list->count + 1U) != MANO_OK) {
        return MANO_ERR_ALLOC;
    }

    char *content_copy = mano_net_str_dup(content != NULL ? content : "",
                                          content != NULL ? content_size : 0U);

    if (content_copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_bot_message_t message = {
        MANO_BOT_ROLE_ASSISTANT, content_copy, NULL, {0}};

    if (calls != NULL && call_count != 0U) {
        message.tool_calls.items = calloc(call_count, sizeof(*calls));

        if (message.tool_calls.items == NULL) {
            free(content_copy);
            return MANO_ERR_ALLOC;
        }

        message.tool_calls.capacity = call_count;

        for (size_t index = 0U; index < call_count; ++index) {
            if (mano_chat_tool_call_init(
                    &message.tool_calls.items[index], calls[index].id,
                    calls[index].id != NULL ? strlen(calls[index].id) : 0U,
                    calls[index].name,
                    calls[index].name != NULL ? strlen(calls[index].name) : 0U,
                    calls[index].arguments,
                    calls[index].arguments != NULL
                        ? strlen(calls[index].arguments)
                        : 0U) != MANO_OK) {
                message.tool_calls.count = index;
                destroy_message(&message);
                return MANO_ERR_ALLOC;
            }

            message.tool_calls.count = index + 1U;
        }
    }

    list->items[list->count++] = message;
    return MANO_OK;
}
