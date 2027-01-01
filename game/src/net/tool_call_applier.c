#include "manotete/game/net/tool_call_applier.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/model_common.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_brain_tone.h"
#include "manotete/game/net/net_collections.h"

static void record_kind(mano_bot_action_t *action, const char *text,
                        size_t text_size, mano_bot_tool_result_kind_t kind) {
    MANO_NET_LIST_PUSH(&action->results,
                       mano_net_str_dup(text != NULL ? text : "", text_size));

    MANO_NET_LIST_PUSH(&action->result_params, mano_net_str_dup("", 0U));
    MANO_NET_LIST_PUSH(&action->result_targets, mano_net_str_dup("", 0U));
    MANO_NET_LIST_PUSH(&action->result_kinds, kind);
}

static void record_kind_lit(mano_bot_action_t *action, const char *text,
                            mano_bot_tool_result_kind_t kind) {
    record_kind(action, text, strlen(text), kind);
}

static void record_param(mano_bot_action_t *action, const char *text,
                         size_t text_size, mano_bot_tool_result_kind_t kind,
                         const char *param, size_t param_size) {
    MANO_NET_LIST_PUSH(&action->results,
                       mano_net_str_dup(text != NULL ? text : "", text_size));

    MANO_NET_LIST_PUSH(
        &action->result_params,
        mano_net_str_dup(param != NULL ? param : "", param_size));

    MANO_NET_LIST_PUSH(&action->result_targets, mano_net_str_dup("", 0U));
    MANO_NET_LIST_PUSH(&action->result_kinds, kind);
}

static void record_item_call(mano_bot_action_t *action,
                             mano_item_action_kind_t kind, uint32_t item,
                             const char *target, size_t target_size,
                             mano_bot_tool_result_kind_t placeholder) {
    const size_t result_index = action->results.count;
    record_kind_lit(action, "The item action was not completed.", placeholder);

    mano_bot_item_call_t call;
    memset(&call, 0, sizeof(call));
    call.kind = kind;
    call.item = item;
    call.target = target != NULL ? mano_net_str_dup(target, target_size) : NULL;
    call.result_index = result_index;
    MANO_NET_LIST_PUSH(&action->item_calls, call);
}

static char *folded_name(const char *text, size_t size) {
    mano_text_result_t folded = mano_name_folded(text, size);
    return folded.status == MANO_OK ? folded.text : NULL;
}

static int32_t scene_index_folded(const mano_map_t *map, const char *name,
                                  size_t name_size) {
    char *wanted = folded_name(name, name_size);

    if (wanted == NULL || wanted[0] == '\0') {
        free(wanted);
        return -1;
    }

    for (size_t index = 0U; index < map->scenes.count; ++index) {
        const char *scene_name = map->scenes.items[index].name;

        char *candidate =
            folded_name(scene_name != NULL ? scene_name : "",
                        scene_name != NULL ? strlen(scene_name) : 0U);

        const bool match = candidate != NULL && strcmp(candidate, wanted) == 0;
        free(candidate);

        if (match) {
            free(wanted);
            return (int32_t)index;
        }
    }

    free(wanted);
    return -1;
}

static char *path_names(const mano_map_t *map, const int32_t *path,
                        size_t count) {
    size_t total = 1U;

    for (size_t index = 0U; index < count; ++index) {
        const char *name = map->scenes.items[(size_t)path[index]].name;
        total += (name != NULL ? strlen(name) : 0U) + 2U;
    }

    char *out = malloc(total);

    if (out == NULL) {
        return NULL;
    }

    size_t used = 0U;

    for (size_t index = 0U; index < count; ++index) {
        const char *name = map->scenes.items[(size_t)path[index]].name;

        if (index != 0U) {
            memcpy(out + used, ", ", 2U);
            used += 2U;
        }

        if (name != NULL) {
            const size_t size = strlen(name);
            memcpy(out + used, name, size);
            used += size;
        }
    }

    out[used] = '\0';
    return out;
}

static void apply_move(mano_bot_action_t *action, const mano_map_t *map,
                       int32_t scene, const char *arguments,
                       size_t arguments_size) {
    char *requested =
        mano_bot_tool_argument(arguments, arguments_size, "scene", 5U);

    const int32_t target =
        requested != NULL
            ? scene_index_folded(map, requested, strlen(requested))
            : -1;

    free(requested);

    if (target < 0) {
        record_kind_lit(action, "Unknown scene.",
                        MANO_BOT_TOOL_RESULT_UNKNOWN_SCENE);

        return;
    }

    if (scene < 0 || (size_t)scene >= map->scenes.count ||
        !mano_map_scene_is_adjacent(map, (size_t)scene, (size_t)target)) {
        record_kind_lit(action, "That scene is not adjacent to you.",
                        MANO_BOT_TOOL_RESULT_NOT_ADJACENT);

        return;
    }

    action->move = true;
    action->scene = target;

    const char *name = map->scenes.items[(size_t)target].name;
    const size_t name_size = name != NULL ? strlen(name) : 0U;
    const char *prefix = "You moved to ";
    const size_t text_size = strlen(prefix) + name_size + 1U;
    char *text = malloc(text_size + 1U);

    if (text != NULL) {
        memcpy(text, prefix, strlen(prefix));
        memcpy(text + strlen(prefix), name != NULL ? name : "", name_size);
        text[text_size - 1U] = '.';
        text[text_size] = '\0';

        record_param(action, text, text_size, MANO_BOT_TOOL_RESULT_MOVED, name,
                     name_size);

        free(text);
    }
}

static void apply_path(mano_bot_action_t *action, const mano_map_t *map,
                       int32_t scene, const char *arguments,
                       size_t arguments_size) {
    char *requested =
        mano_bot_tool_argument(arguments, arguments_size, "scene", 5U);

    const int32_t target =
        requested != NULL
            ? scene_index_folded(map, requested, strlen(requested))
            : -1;

    free(requested);

    if (target < 0) {
        record_kind_lit(action, "Unknown scene.",
                        MANO_BOT_TOOL_RESULT_UNKNOWN_SCENE);

        return;
    }

    const char *name = map->scenes.items[(size_t)target].name;
    const size_t name_size = name != NULL ? strlen(name) : 0U;

    if (target == scene) {
        const size_t text_size = 19U + name_size;
        char *text = malloc(text_size + 1U);

        if (text != NULL) {
            memcpy(text, "You are already in ", 19U);
            memcpy(text + 19U, name != NULL ? name : "", name_size);
            text[text_size - 1U] = '.';
            text[text_size] = '\0';

            record_param(action, text, text_size,
                         MANO_BOT_TOOL_RESULT_ALREADY_THERE, name, name_size);

            free(text);
        }

        return;
    }

    size_t path_count = 0U;
    int32_t *path = mano_bot_path_to_scene(map, scene, target, &path_count);

    if (path == NULL || path_count == 0U) {
        const size_t text_size = 18U + name_size;
        char *text = malloc(text_size + 1U);

        if (text != NULL) {
            memcpy(text, "No path leads to ", 17U);
            memcpy(text + 17U, name != NULL ? name : "", name_size);
            text[text_size - 1U] = '.';
            text[text_size] = '\0';

            record_param(action, text, text_size,
                         MANO_BOT_TOOL_RESULT_PATH_NONE, name, name_size);

            free(text);
        }

        free(path);
        return;
    }

    char *names = path_names(map, path, path_count);

    if (names != NULL) {
        const size_t names_size = strlen(names);
        const size_t text_size = 13U + names_size + 1U;
        char *text = malloc(text_size + 1U);

        if (text != NULL) {
            memcpy(text, "The path is: ", 13U);
            memcpy(text + 13U, names, names_size);
            text[text_size - 1U] = '.';
            text[text_size] = '\0';

            record_param(action, text, text_size,
                         MANO_BOT_TOOL_RESULT_PATH_FOUND, names, names_size);

            free(text);
        }

        free(names);
    }

    free(path);
}

static void apply_expression(mano_bot_action_t *action,
                             const mano_bot_repertoire_t *repertoire,
                             const char *arguments, size_t arguments_size) {
    char *requested =
        mano_bot_tool_argument(arguments, arguments_size, "expression", 10U);

    if (requested == NULL) {
        record_kind_lit(action, "Unknown expression.",
                        MANO_BOT_TOOL_RESULT_UNKNOWN_EXPRESSION);

        return;
    }

    const size_t requested_size = strlen(requested);

    for (size_t index = 0U; index < repertoire->expressions.count; ++index) {
        const char *name = repertoire->expressions.items[index];

        if (name != NULL && strcmp(name, requested) == 0) {
            action->expression = true;
            action->expression_index = (uint32_t)index;
            const size_t text_size = 23U + requested_size;
            char *text = malloc(text_size + 1U);

            if (text != NULL) {
                memcpy(text, "Your expression is now ", 23U);
                memcpy(text + 23U, requested, requested_size);
                text[text_size - 1U] = '.';
                text[text_size] = '\0';

                record_param(action, text, text_size,
                             MANO_BOT_TOOL_RESULT_EXPRESSION_SET, name,
                             requested_size);

                free(text);
            }

            free(requested);
            return;
        }
    }

    free(requested);

    record_kind_lit(action, "Unknown expression.",
                    MANO_BOT_TOOL_RESULT_UNKNOWN_EXPRESSION);
}

static void apply_tone(mano_bot_action_t *action, const char *arguments,
                       size_t arguments_size) {
    char *requested =
        mano_bot_tool_argument(arguments, arguments_size, "tone", 4U);

    const size_t size = requested != NULL ? strlen(requested) : 0U;

    if (size == 0U) {
        free(requested);
        action->tone_set = true;
        action->tone = MANO_TTS_TONE_DEFAULT;

        record_param(action, "Tone cleared.", 13U,
                     MANO_BOT_TOOL_RESULT_TONE_CLEARED, "", 0U);

        return;
    }

    const mano_tone_token_entry_t *entry =
        mano_tone_token_find(requested, size);

    if (entry == NULL) {
        char *tokens = mano_tone_token_list();
        const char *prefix = "Unknown tone. Available tones: ";
        const size_t prefix_size = strlen(prefix);
        const size_t tokens_size = tokens != NULL ? strlen(tokens) : 0U;
        char *text = malloc(prefix_size + tokens_size + 2U);

        if (text != NULL) {
            memcpy(text, prefix, prefix_size);

            if (tokens != NULL) {
                memcpy(text + prefix_size, tokens, tokens_size);
            }

            text[prefix_size + tokens_size] = '.';
            text[prefix_size + tokens_size + 1U] = '\0';

            record_kind(action, text, prefix_size + tokens_size + 1U,
                        MANO_BOT_TOOL_RESULT_UNKNOWN_TONE);

            free(text);
        }

        free(tokens);
        free(requested);
        return;
    }

    action->tone_set = true;
    action->tone = entry->tone;
    const char *prefix = "Tone set to ";
    const size_t prefix_size = strlen(prefix);
    char *text = malloc(prefix_size + size + 2U);

    if (text != NULL) {
        memcpy(text, prefix, prefix_size);
        memcpy(text + prefix_size, requested, size);
        text[prefix_size + size] = '.';
        text[prefix_size + size + 1U] = '\0';

        record_param(action, text, prefix_size + size + 1U,
                     MANO_BOT_TOOL_RESULT_TONE_SET, requested, size);

        free(text);
    }

    free(requested);
}

static void apply_preset(mano_bot_action_t *action,
                         const mano_bot_repertoire_t *repertoire,
                         const char *arguments, size_t arguments_size) {
    char *requested =
        mano_bot_tool_argument(arguments, arguments_size, "preset", 6U);

    if (requested == NULL) {
        record_kind_lit(action, "Unknown preset.",
                        MANO_BOT_TOOL_RESULT_UNKNOWN_PRESET);

        return;
    }

    const size_t requested_size = strlen(requested);

    for (size_t index = 0U; index < repertoire->presets.count; ++index) {
        const char *name = repertoire->presets.items[index];

        if (name == NULL || strcmp(name, requested) != 0) {
            continue;
        }

        for (size_t result = action->result_kinds.count; result > 0U;
             --result) {
            if (action->result_kinds.items[result - 1U] !=
                MANO_BOT_TOOL_RESULT_PRESET_SPOKEN) {
                continue;
            }

            action->result_kinds.items[result - 1U] =
                MANO_BOT_TOOL_RESULT_PRESET_REPLACED;

            free(action->results.items[result - 1U]);

            action->results.items[result - 1U] = mano_net_str_dup(
                "A later call spoke another preset instead.",
                strlen("A later call spoke another preset instead."));

            break;
        }

        action->preset = true;
        action->preset_index = index;

        const char *prefix = "You spoke the preset ";
        const size_t prefix_size = strlen(prefix);
        const size_t text_size = prefix_size + requested_size + 1U;
        char *text = malloc(text_size + 1U);

        if (text != NULL) {
            memcpy(text, prefix, prefix_size);
            memcpy(text + prefix_size, requested, requested_size);
            text[text_size - 1U] = '.';
            text[text_size] = '\0';

            record_param(action, text, text_size,
                         MANO_BOT_TOOL_RESULT_PRESET_SPOKEN, name,
                         requested_size);

            free(text);
        }

        free(requested);
        return;
    }

    free(requested);

    record_kind_lit(action, "Unknown preset.",
                    MANO_BOT_TOOL_RESULT_UNKNOWN_PRESET);
}

static void apply_memo(mano_bot_action_t *action, const char *arguments,
                       size_t arguments_size) {
    char *arguments_value =
        mano_bot_tool_argument(arguments, arguments_size, "memo", 4U);

    const char *raw = arguments_value != NULL ? arguments_value : "";
    const size_t raw_size = strlen(raw);
    size_t start = 0U;
    size_t note_size = 0U;
    mano_utf8_trim_ascii(raw, raw_size, &start, &note_size);
    const char *note = raw + start;

    const size_t kept_size =
        mano_bot_utf8_prefix(note, note_size, MANO_BOT_MEMO_BYTES);

    action->memo_set = true;
    action->memo = mano_net_str_dup(note, kept_size);

    if (kept_size == 0U) {
        record_param(action, "Memo cleared.", 13U,
                     MANO_BOT_TOOL_RESULT_MEMO_CLEARED, "", 0U);
    } else if (kept_size < note_size) {
        const char *text =
            "Memo saved. Your note was longer than the room allows, so only "
            "its beginning was kept.";

        record_param(action, text, strlen(text),
                     MANO_BOT_TOOL_RESULT_MEMO_TRUNCATED, "", 0U);
    } else {
        record_param(action, "Memo saved.", 11U, MANO_BOT_TOOL_RESULT_MEMO_SET,
                     "", 0U);
    }

    free(arguments_value);
}

static void apply_item(mano_bot_action_t *action, const char *name,
                       const char *arguments, size_t arguments_size) {
    if (strcmp(name, "search_item") == 0) {
        record_item_call(action, MANO_ITEM_ACTION_SEARCH, 0U, NULL, 0U,
                         MANO_BOT_TOOL_RESULT_ITEM_SEARCH);

        return;
    }

    uint32_t item_id = 0U;

    if (!mano_bot_tool_uint_argument(arguments, arguments_size, "item", 4U,
                                     &item_id)) {
        record_kind_lit(
            action,
            "The call did not include a valid item id. Use the number after # "
            "in your item list.",
            MANO_BOT_TOOL_RESULT_ITEM_INVALID_ID);

        return;
    }

    if (strcmp(name, "show_item") == 0) {
        record_item_call(action, MANO_ITEM_ACTION_SHOW, item_id, NULL, 0U,
                         MANO_BOT_TOOL_RESULT_ITEM_SHOW);

        return;
    }

    if (strcmp(name, "drop_item") == 0) {
        record_item_call(action, MANO_ITEM_ACTION_DROP, item_id, NULL, 0U,
                         MANO_BOT_TOOL_RESULT_ITEM_DROP);

        return;
    }

    char *target =
        mano_bot_tool_argument(arguments, arguments_size, "target", 6U);

    const char *raw = target != NULL ? target : "";
    size_t start = 0U;
    size_t length = 0U;
    mano_utf8_trim_ascii(raw, strlen(raw), &start, &length);

    if (length == 0U) {
        free(target);

        record_kind_lit(action,
                        "The call did not name a character to give the item "
                        "to.",
                        MANO_BOT_TOOL_RESULT_ITEM_TARGET_MISSING);

        return;
    }

    record_item_call(action, MANO_ITEM_ACTION_GIVE, item_id, raw + start,
                     length, MANO_BOT_TOOL_RESULT_ITEM_GIVE);

    free(target);
}

mano_bot_action_t
mano_tool_call_apply(const mano_chat_tool_call_list_t *calls,
                     const mano_map_t *map, int32_t scene,
                     const mano_bot_repertoire_t *repertoire) {
    mano_bot_action_t action;
    memset(&action, 0, sizeof(action));

    if (calls == NULL) {
        return action;
    }

    for (size_t index = 0U; index < calls->count; ++index) {
        const mano_chat_tool_call_t *call = &calls->items[index];
        const char *name = call->name != NULL ? call->name : "";
        const char *arguments = call->arguments != NULL ? call->arguments : "";
        const size_t arguments_size = strlen(arguments);

        if (strcmp(name, "move_to_adjacent_scene") == 0) {
            apply_move(&action, map, scene, arguments, arguments_size);
        } else if (strcmp(name, "query_path_to_scene") == 0) {
            apply_path(&action, map, scene, arguments, arguments_size);
        } else if (strcmp(name, "switch_expression") == 0) {
            apply_expression(&action, repertoire, arguments, arguments_size);
        } else if (strcmp(name, "set_delivery_tone") == 0) {
            apply_tone(&action, arguments, arguments_size);
        } else if (strcmp(name, "speak_preset") == 0) {
            apply_preset(&action, repertoire, arguments, arguments_size);
        } else if (strcmp(name, "set_memo") == 0) {
            apply_memo(&action, arguments, arguments_size);
        } else if (strcmp(name, "search_item") == 0 ||
                   strcmp(name, "show_item") == 0 ||
                   strcmp(name, "give_item") == 0 ||
                   strcmp(name, "drop_item") == 0) {
            apply_item(&action, name, arguments, arguments_size);
        } else if (strcmp(name, "do_nothing") == 0) {
            action.noop = true;

            record_kind_lit(&action, "You do nothing.",
                            MANO_BOT_TOOL_RESULT_NOTHING);
        } else {
            record_param(&action, "Unknown tool.", 13U,
                         MANO_BOT_TOOL_RESULT_UNKNOWN_TOOL, name, strlen(name));
        }
    }

    return action;
}
