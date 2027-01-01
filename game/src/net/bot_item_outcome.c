#include "manotete/game/net/bot_item_outcome.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_ops.h"

void mano_bot_item_target_list_destroy(mano_bot_item_target_list_t *list) {
    if (list == NULL) {
        return;
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void mano_bot_item_set_outcome(mano_bot_action_t *action,
                               const mano_bot_item_call_t *call,
                               mano_bot_tool_result_kind_t kind,
                               const char *text, size_t text_size,
                               const char *param, size_t param_size,
                               const char *target, size_t target_size) {
    if (action == NULL || call == NULL ||
        call->result_index >= action->results.count ||
        call->result_index >= action->result_kinds.count) {
        return;
    }

    char *copy = mano_net_str_dup(text, text_size);
    free(action->results.items[call->result_index]);
    action->results.items[call->result_index] = copy;
    action->result_kinds.items[call->result_index] = kind;

    if (call->result_index < action->result_params.count) {
        free(action->result_params.items[call->result_index]);

        action->result_params.items[call->result_index] =
            mano_net_str_dup(param, param_size);
    }

    if (call->result_index < action->result_targets.count) {
        free(action->result_targets.items[call->result_index]);

        action->result_targets.items[call->result_index] =
            mano_net_str_dup(target, target_size);
    }
}

void mano_bot_item_set_error(mano_bot_action_t *action,
                             const mano_bot_item_call_t *call,
                             mano_item_error_t error) {
    switch (error) {
    case MANO_ITEM_ERROR_NOTFOUND:
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_NOT_FOUND,
            "No item has that id. Check the item lists in your current "
            "situation.",
            strlen("No item has that id. Check the item lists in your current "
                   "situation."),
            "", 0U, "", 0U);

        return;

    case MANO_ITEM_ERROR_INVALIDLOCATION:
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_NOT_HELD,
            "You do not hold that item. Check the items you hold in your "
            "current situation.",
            strlen("You do not hold that item. Check the items you hold in "
                   "your current situation."),
            "", 0U, "", 0U);

        return;

    default:
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_FAILED,
            "The item action could not be completed. Try again.",
            strlen("The item action could not be completed. Try again."), "",
            0U, "", 0U);

        return;
    }
}

mano_uint32_list_t
mano_bot_item_floor_ids(const mano_item_definition_list_t *items,
                        int32_t scene) {
    mano_uint32_list_t ids = {0};

    if (items == NULL) {
        return ids;
    }

    for (size_t index = 0U; index < items->count; ++index) {
        if (items->items[index].where.kind == MANO_ITEM_LOCATION_SCENE &&
            items->items[index].where.scene == scene) {
            MANO_NET_LIST_PUSH(&ids, items->items[index].id);
        }
    }

    return ids;
}

const mano_item_definition_t *
mano_bot_item_find_definition(const mano_item_definition_list_t *items,
                              uint32_t id) {
    if (items == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < items->count; ++index) {
        if (items->items[index].id == id) {
            return &items->items[index];
        }
    }

    return NULL;
}

const mano_item_definition_t *
mano_bot_item_found(const mano_item_definition_list_t *items,
                    const mano_uint32_list_t *floor_ids, int32_t scene) {
    if (items == NULL || floor_ids == NULL) {
        return NULL;
    }

    for (size_t index = 0U; index < floor_ids->count; ++index) {
        const mano_item_definition_t *entry =
            mano_bot_item_find_definition(items, floor_ids->items[index]);

        if (entry != NULL && (entry->where.kind != MANO_ITEM_LOCATION_SCENE ||
                              entry->where.scene != scene)) {
            return entry;
        }
    }

    return NULL;
}

void mano_bot_item_set_search_outcome(mano_bot_action_t *action,
                                      const mano_bot_item_call_t *call,
                                      const mano_item_definition_t *picked) {
    if (picked == NULL) {
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_NOTHING_FOUND,
            "You found nothing.", strlen("You found nothing."), "", 0U, "", 0U);

        return;
    }

    char *label = mano_bot_item_label(picked);
    const size_t label_size = label != NULL ? strlen(label) : 0U;
    const char *prefix = "You found ";
    const size_t text_size = strlen(prefix) + label_size + 1U;
    char *text = malloc(text_size + 1U);

    if (text != NULL) {
        memcpy(text, prefix, strlen(prefix));
        memcpy(text + strlen(prefix), label != NULL ? label : "", label_size);
        text[text_size - 1U] = '.';
        text[text_size] = '\0';

        mano_bot_item_set_outcome(action, call, MANO_BOT_TOOL_RESULT_ITEM_FOUND,
                                  text, text_size, label, label_size, "", 0U);

        free(text);
    }

    free(label);
}

mano_bot_item_target_list_t mano_bot_item_targets(
    const mano_server_peer_list_t *peers, const mano_server_bot_list_t *bots,
    const mano_server_role_list_t *roles, const mano_server_bot_t *bot) {
    mano_bot_item_target_list_t targets = {0};

    if (bot == NULL) {
        return targets;
    }

    const int32_t scene = bot->info.scene;

    if (peers != NULL) {
        for (size_t index = 0U; index < peers->count; ++index) {
            const mano_server_peer_t *peer = &peers->items[index];

            const size_t name_size = mano_text_length(
                peer->info.character_name, sizeof(peer->info.character_name));

            if (mano_holds_slot(peer) && peer->ingame && !peer->observer &&
                peer->info.scene == scene && name_size != 0U) {
                const mano_bot_item_target_t target = {
                    peer->info.character_name, name_size, peer->id};

                MANO_NET_LIST_PUSH(&targets, target);
            }
        }
    }

    if (bots != NULL) {
        for (size_t index = 0U; index < bots->count; ++index) {
            const mano_server_bot_t *other = &bots->items[index];

            const size_t name_size = other->character_name != NULL
                                         ? strlen(other->character_name)
                                         : 0U;

            if (other->player_id != bot->player_id &&
                mano_bot_in_room(other->status) && other->info.scene == scene &&
                name_size != 0U) {
                const mano_bot_item_target_t target = {
                    other->character_name, name_size, other->player_id};

                MANO_NET_LIST_PUSH(&targets, target);
            }
        }
    }

    if (roles != NULL) {
        for (size_t index = 0U; index < roles->count; ++index) {
            const mano_server_role_t *role = &roles->items[index];

            const size_t name_size =
                mano_text_length(role->name, sizeof(role->name));

            if (role->unique && role->holder == 0U &&
                role->info.scene == scene && name_size != 0U) {
                const mano_bot_item_target_t target = {role->name, name_size,
                                                       role->virtual_id};

                MANO_NET_LIST_PUSH(&targets, target);
            }
        }
    }

    return targets;
}

static char *folded_text(const char *text, size_t size) {
    mano_text_result_t folded = mano_name_folded(text, size);
    return folded.status == MANO_OK ? folded.text : NULL;
}

uint32_t mano_bot_item_resolve_target(const mano_server_peer_list_t *peers,
                                      const mano_server_bot_list_t *bots,
                                      const mano_server_role_list_t *roles,
                                      const mano_server_bot_t *bot,
                                      const mano_bot_item_call_t *call,
                                      char *out_target_name,
                                      size_t out_capacity, bool *out_self) {
    if (out_self != NULL) {
        *out_self = false;
    }

    if (out_target_name != NULL && out_capacity != 0U) {
        out_target_name[0] = '\0';
    }

    if (bot == NULL || call == NULL || call->target == NULL) {
        return 0U;
    }

    char *wanted = folded_text(call->target, strlen(call->target));

    if (wanted == NULL || wanted[0] == '\0') {
        free(wanted);
        return 0U;
    }

    const char *own = bot->character_name != NULL ? bot->character_name : "";
    char *own_folded = folded_text(own, strlen(own));

    if (own_folded != NULL && strcmp(own_folded, wanted) == 0) {
        if (out_self != NULL) {
            *out_self = true;
        }

        const size_t own_size = strlen(own);

        if (out_target_name != NULL && out_capacity > own_size) {
            memcpy(out_target_name, own, own_size);
            out_target_name[own_size] = '\0';
        }

        free(own_folded);
        free(wanted);
        return bot->player_id;
    }

    free(own_folded);

    mano_bot_item_target_list_t targets =
        mano_bot_item_targets(peers, bots, roles, bot);

    uint32_t found = 0U;

    for (size_t index = 0U; index < targets.count; ++index) {
        const mano_bot_item_target_t *target = &targets.items[index];
        char *candidate = folded_text(target->name, target->name_size);

        if (candidate != NULL && strcmp(candidate, wanted) == 0) {
            found = target->id;

            if (out_target_name != NULL && out_capacity > target->name_size) {
                memcpy(out_target_name, target->name, target->name_size);
                out_target_name[target->name_size] = '\0';
            }

            free(candidate);
            break;
        }

        free(candidate);
    }

    mano_bot_item_target_list_destroy(&targets);
    free(wanted);
    return found;
}

bool mano_bot_item_give_target_ready(mano_bot_action_t *action,
                                     const mano_bot_item_call_t *call,
                                     uint32_t self_id, uint32_t target_id) {
    if (target_id == self_id) {
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_TARGET_SELF,
            "You cannot give an item to yourself.",
            strlen("You cannot give an item to yourself."), "", 0U, "", 0U);

        return false;
    }

    if (target_id == 0U) {
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_TARGET_NOT_FOUND,
            "No one in this scene has that character name. Check the present "
            "characters in your current situation.",
            strlen("No one in this scene has that character name. Check the "
                   "present characters in your current situation."),
            "", 0U, "", 0U);

        return false;
    }

    return true;
}

void mano_bot_item_set_action_outcome(mano_bot_action_t *action,
                                      const mano_bot_item_call_t *call,
                                      const mano_item_definition_t *entry,
                                      const char *target_name,
                                      size_t target_size) {
    char *label = entry != NULL ? mano_bot_item_label(entry) : NULL;
    const size_t label_size = label != NULL ? strlen(label) : 0U;

    if (call->kind == MANO_ITEM_ACTION_SHOW) {
        const char *prefix = "You showed ";
        const size_t text_size = strlen(prefix) + label_size + 1U;
        char *text = malloc(text_size + 1U);

        if (text != NULL) {
            memcpy(text, prefix, strlen(prefix));

            memcpy(text + strlen(prefix), label != NULL ? label : "",
                   label_size);

            text[text_size - 1U] = '.';
            text[text_size] = '\0';

            mano_bot_item_set_outcome(action, call,
                                      MANO_BOT_TOOL_RESULT_ITEM_SHOWN, text,
                                      text_size, label, label_size, "", 0U);

            free(text);
        }
    } else if (call->kind == MANO_ITEM_ACTION_GIVE) {
        const char *prefix = "You gave ";
        const char *middle = " to ";

        const size_t text_size =
            strlen(prefix) + label_size + strlen(middle) + target_size + 1U;

        char *text = malloc(text_size + 1U);

        if (text != NULL) {
            size_t used = 0U;
            memcpy(text + used, prefix, strlen(prefix));
            used += strlen(prefix);
            memcpy(text + used, label != NULL ? label : "", label_size);
            used += label_size;
            memcpy(text + used, middle, strlen(middle));
            used += strlen(middle);

            memcpy(text + used, target_name != NULL ? target_name : "",
                   target_size);

            used += target_size;
            text[used++] = '.';
            text[used] = '\0';

            mano_bot_item_set_outcome(
                action, call, MANO_BOT_TOOL_RESULT_ITEM_GIVEN, text, used,
                label, label_size, target_name, target_size);

            free(text);
        }
    } else {
        const char *prefix = "You dropped ";
        const char *suffix = " here.";
        const size_t text_size = strlen(prefix) + label_size + strlen(suffix);
        char *text = malloc(text_size + 1U);

        if (text != NULL) {
            size_t used = 0U;
            memcpy(text + used, prefix, strlen(prefix));
            used += strlen(prefix);
            memcpy(text + used, label != NULL ? label : "", label_size);
            used += label_size;
            memcpy(text + used, suffix, strlen(suffix));
            used += strlen(suffix);
            text[used] = '\0';

            mano_bot_item_set_outcome(action, call,
                                      MANO_BOT_TOOL_RESULT_ITEM_DROPPED, text,
                                      used, label, label_size, "", 0U);

            free(text);
        }
    }

    free(label);
}
