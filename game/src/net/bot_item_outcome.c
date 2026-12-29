#include "manotete/game/net/bot_item_outcome.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_ops.h"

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
            0U, "", 0U, "", 0U);

        return;

    case MANO_ITEM_ERROR_INVALIDLOCATION:
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_NOT_HELD,
            "You do not hold that item. Check the items you hold in your "
            "current situation.",
            0U, "", 0U, "", 0U);

        return;

    case MANO_ITEM_ERROR_PENDING:
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_COOLDOWN,
            "That item action is still pending. Try again shortly.", 0U, "", 0U,
            "", 0U);

        return;

    default:
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_FAILED,
            "The item action could not be completed. Try again.", 0U, "", 0U,
            "", 0U);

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
        const uint32_t id = floor_ids->items[index];

        const mano_item_definition_t *entry =
            mano_bot_item_find_definition(items, id);

        if (entry == NULL || entry->where.kind != MANO_ITEM_LOCATION_SCENE ||
            entry->where.scene != scene) {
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
            "Nothing was found on the floor here.", 0U, "", 0U, "", 0U);
    } else {
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_FOUND,
            "You picked up an item.", 0U,
            picked->name != NULL ? picked->name : "",
            picked->name != NULL ? strlen(picked->name) : 0U, "", 0U);
    }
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

            if (!peer->joined || peer->info.scene != scene) {
                continue;
            }

            const char *name = peer->info.character_name[0] != '\0'
                                   ? peer->info.character_name
                                   : peer->info.nickname;

            mano_bot_item_target_t target = {name, strlen(name), peer->id};
            MANO_NET_LIST_PUSH(&targets, target);
        }
    }

    if (bots != NULL) {
        for (size_t index = 0U; index < bots->count; ++index) {
            const mano_server_bot_t *other = &bots->items[index];

            if (other->player_id == bot->player_id ||
                other->info.scene != scene) {
                continue;
            }

            const char *name = other->character_name;

            mano_bot_item_target_t target = {
                name, name != NULL ? strlen(name) : 0U, other->player_id};

            MANO_NET_LIST_PUSH(&targets, target);
        }
    }

    if (roles != NULL) {
        for (size_t index = 0U; index < roles->count; ++index) {
            const mano_server_role_t *role = &roles->items[index];

            if (role->holder != 0U) {
                continue;
            }

            mano_bot_item_target_t target = {role->name, strlen(role->name),
                                             role->virtual_id};

            MANO_NET_LIST_PUSH(&targets, target);
        }
    }

    return targets;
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

    const char *own_name = bot->character_name;
    const size_t own_size = own_name != NULL ? strlen(own_name) : 0U;
    const size_t target_size = strlen(call->target);

    if (own_size == target_size &&
        (own_size == 0U || memcmp(own_name, call->target, own_size) == 0)) {
        if (out_self != NULL) {
            *out_self = true;
        }

        if (out_target_name != NULL && out_capacity > own_size) {
            memcpy(out_target_name, own_name, own_size);
            out_target_name[own_size] = '\0';
        }

        return bot->player_id;
    }

    mano_bot_item_target_list_t targets =
        mano_bot_item_targets(peers, bots, roles, bot);

    uint32_t found = 0U;

    for (size_t index = 0U; index < targets.count; ++index) {
        const mano_bot_item_target_t *target = &targets.items[index];

        if (target->name_size == target_size && target->name != NULL &&
            memcmp(target->name, call->target, target_size) == 0) {
            found = target->id;

            if (out_target_name != NULL && out_capacity > target->name_size) {
                memcpy(out_target_name, target->name, target->name_size);
                out_target_name[target->name_size] = '\0';
            }

            break;
        }
    }

    MANO_NET_LIST_DESTROY(&targets);
    return found;
}

bool mano_bot_item_give_target_ready(mano_bot_action_t *action,
                                     const mano_bot_item_call_t *call,
                                     uint32_t self_id, uint32_t target_id) {
    if (target_id == 0U) {
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_TARGET_NOT_FOUND,
            "No presence here has that name.", 0U, "", 0U, "", 0U);

        return false;
    }

    if (target_id == self_id) {
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_TARGET_SELF,
            "You cannot give an item to yourself.", 0U, "", 0U, "", 0U);

        return false;
    }

    return true;
}

void mano_bot_item_set_action_outcome(mano_bot_action_t *action,
                                      const mano_bot_item_call_t *call,
                                      const mano_item_definition_t *entry,
                                      const char *target_name,
                                      size_t target_size) {
    if (entry == NULL) {
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_NOT_FOUND,
            "That item no longer exists.", 0U, "", 0U, "", 0U);

        return;
    }

    const char *name = entry->name != NULL ? entry->name : "";
    const size_t name_size = strlen(name);

    switch (call->kind) {
    case MANO_ITEM_ACTION_GIVE:
        mano_bot_item_set_outcome(action, call, MANO_BOT_TOOL_RESULT_ITEM_GIVEN,
                                  "You gave the item.", 0U, name, name_size,
                                  target_name, target_size);

        break;

    case MANO_ITEM_ACTION_DROP:
        mano_bot_item_set_outcome(
            action, call, MANO_BOT_TOOL_RESULT_ITEM_DROPPED,
            "You dropped the item.", 0U, name, name_size, "", 0U);

        break;

    default:
        mano_bot_item_set_outcome(action, call, MANO_BOT_TOOL_RESULT_ITEM_SHOWN,
                                  "You showed the item.", 0U, name, name_size,
                                  "", 0U);

        break;
    }
}
