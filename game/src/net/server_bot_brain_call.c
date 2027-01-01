#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text.h"
#include "manotete/game/data/tone.h"
#include "manotete/game/item/item.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_item_outcome.h"
#include "manotete/game/net/bot_voice_wait_queue.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots.h"
#include "manotete/game/net/server_bots_context.h"
#include "manotete/game/net/server_bots_private.h"
#include "manotete/game/net/server_bots_status.h"
#include "manotete/game/net/server_state_accessors.h"

void mano_bot_reset_voice_wait(mano_server_bot_t *bot) {
    if (bot == NULL) {
        return;
    }

    bot->voice_wait_count = 0U;
    bot->voice_wait_head = 0U;
    bot->voice_wait_after_ticks = 0ULL;
    bot->pending_move = false;
    bot->pending_move_utterance = 0U;
}

void mano_bot_refresh_identity(mano_server_bot_t *bot) {
    if (bot == NULL) {
        return;
    }

    const char *id = bot->character_id != NULL ? bot->character_id : "";
    const char *name = bot->character_name != NULL ? bot->character_name : "";

    memset(bot->info.character_id, 0, sizeof(bot->info.character_id));
    memset(bot->info.character_name, 0, sizeof(bot->info.character_name));
    memset(bot->info.nickname, 0, sizeof(bot->info.nickname));

    memcpy(bot->info.character_id, id,
           mano_text_length(id, sizeof(bot->info.character_id) - 1U));

    memcpy(bot->info.character_name, name,
           mano_text_length(name, sizeof(bot->info.character_name) - 1U));

    const char *display = name[0] != '\0' ? name : id;

    memcpy(bot->info.nickname, display,
           mano_text_length(display, sizeof(bot->info.nickname) - 1U));

    memcpy(bot->info.color, bot->color, sizeof(bot->info.color));
    bot->info.id = bot->player_id;
    bot->info.resource_owner = bot->resource_peer;
    bot->info.bot = 1U;
}

void mano_bot_log_call_failure(const mano_server_bot_t *bot, const char *error,
                               size_t error_size) {
    const char *name =
        bot != NULL && bot->character_name != NULL ? bot->character_name : "";

    if (error == NULL) {
        error_size = 0U;
    }

    char *reason = malloc(error_size + 1U);

    if (reason == NULL) {
        return;
    }

    memcpy(reason, error, error_size);
    reason[error_size] = '\0';

    mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logBotsCallFailed", name,
                          reason);

    free(reason);
}

mano_string_list_t mano_bot_adjacent_scene_names(mano_server_bots_t *controller,
                                                 const mano_server_bot_t *bot) {
    mano_string_list_t names = {0};
    const mano_server_data_t *data = mano_server_bots_private_data(controller);

    if (data == NULL || bot == NULL || data->room == NULL ||
        bot->info.scene < 0 ||
        (size_t)bot->info.scene >= data->room->map.scenes.count) {
        return names;
    }

    const mano_play_scene_t *scene =
        &data->room->map.scenes.items[bot->info.scene];

    for (size_t index = 0U; index < scene->adjacent.count; ++index) {
        const int32_t adjacent = scene->adjacent.items[index];

        if (adjacent < 0 || (size_t)adjacent >= data->room->map.scenes.count) {
            continue;
        }

        const char *name = data->room->map.scenes.items[adjacent].name;

        if (name == NULL || name[0] == '\0') {
            continue;
        }

        char *copy = mano_net_str_dup(name, strlen(name));

        if (copy != NULL) {
            MANO_NET_LIST_PUSH(&names, copy);
        }
    }

    return names;
}

static void destroy_borrowed_names(mano_string_list_t *names) {
    if (names == NULL) {
        return;
    }

    for (size_t index = 0U; index < names->count; ++index) {
        free(names->items[index]);
    }

    free(names->items);
    names->items = NULL;
    names->count = 0U;
    names->capacity = 0U;
}

mano_chat_tool_t *mano_bot_round_tools(mano_server_bots_t *controller,
                                       const mano_server_bot_t *bot,
                                       size_t *out_count) {
    if (out_count != NULL) {
        *out_count = 0U;
    }

    if (controller == NULL || bot == NULL) {
        return NULL;
    }

    const mano_server_data_t *data = mano_server_bots_private_data(controller);

    const bool can_move =
        bot->info.scene >= 0 && data != NULL && data->room != NULL &&
        (size_t)bot->info.scene < data->room->map.scenes.count &&
        data->room->map.scenes.items[bot->info.scene].adjacent.count != 0U;

    const char **expressions =
        bot->expressions_count != 0U ? (const char **)bot->expressions : NULL;

    const char **presets = NULL;
    size_t preset_count = 0U;

    if (bot->parsed.presets.count != 0U) {
        preset_count = bot->parsed.presets.count;
        presets = calloc(preset_count, sizeof(*presets));

        if (presets != NULL) {
            for (size_t index = 0U; index < preset_count; ++index) {
                presets[index] = bot->parsed.presets.items[index].name;
            }
        } else {
            preset_count = 0U;
        }
    }

    const bool tone_available = data != NULL && data->voice_tone;

    mano_chat_tool_t *tools =
        mano_bot_tools(can_move, expressions, bot->expressions_count,
                       tone_available, presets, preset_count, out_count);

    free(presets);
    return tools;
}

static void add_borrowed(mano_bot_string_list_t *list, const char *text) {
    if (text == NULL || text[0] == '\0') {
        return;
    }

    char *copy = mano_net_str_dup(text, strlen(text));

    if (copy != NULL) {
        MANO_NET_LIST_PUSH(list, copy);
    }
}

mano_status_t mano_bot_note_situation(mano_server_bots_t *controller,
                                      mano_server_bot_t *bot) {
    if (controller == NULL || bot == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_server_data_t *data = mano_server_bots_private_data(controller);

    if (data == NULL || data->room == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_bot_situation_t situation;
    memset(&situation, 0, sizeof(situation));

    if (bot->info.scene >= 0 &&
        (size_t)bot->info.scene < data->room->map.scenes.count) {
        const char *scene_name =
            data->room->map.scenes.items[bot->info.scene].name;

        situation.scene_name =
            mano_net_str_dup(scene_name != NULL ? scene_name : "",
                             scene_name != NULL ? strlen(scene_name) : 0U);
    } else {
        situation.scene_name = mano_net_str_dup("", 0U);
    }

    mano_bot_presence_list_t presences = mano_bot_presences(
        &data->peers, mano_server_bots_private_list(controller));

    for (size_t index = 0U; index < presences.count; ++index) {
        const mano_bot_presence_t *presence = &presences.items[index];

        if (presence->id == bot->player_id || !presence->has_scene ||
            presence->scene != bot->info.scene || presence->name == NULL) {
            continue;
        }

        char *label =
            mano_bot_present_label(presence->name, strlen(presence->name),
                                   (mano_gender_kind_t)presence->gender);

        if (label != NULL) {
            MANO_NET_LIST_PUSH(&situation.present_names, label);
            situation.nearby_listeners = true;
        }
    }

    mano_bot_presence_list_destroy(&presences);

    mano_string_list_t adjacent =
        mano_bot_adjacent_scene_names(controller, bot);

    for (size_t index = 0U; index < adjacent.count; ++index) {
        add_borrowed(&situation.adjacent_names, adjacent.items[index]);
    }

    destroy_borrowed_names(&adjacent);

    if (bot->expressions_count != 0U &&
        bot->info.expression < bot->expressions_count &&
        bot->expressions[bot->info.expression] != NULL) {
        const char *expression = bot->expressions[bot->info.expression];
        situation.expression = mano_net_str_dup(expression, strlen(expression));
    }

    if (bot->tone < (uint8_t)MANO_TTS_TONE_COUNT) {
        const char *tone = mano_bot_tone_token((mano_tts_tone_t)bot->tone);
        situation.tone = mano_net_str_dup(tone, strlen(tone));
    }

    if (bot->character_name != NULL) {
        const bool bot_has_role =
            bot->has_role_index && bot->role_index < data->roles.count;

        const bool uses_unique =
            bot_has_role && data->roles.items[bot->role_index].unique &&
            data->roles.items[bot->role_index].holder == bot->player_id;

        if (uses_unique) {
            const mano_item_role_key_t key = {
                .character_id = data->roles.items[bot->role_index].character_id,
                .character_id_size =
                    strlen(data->roles.items[bot->role_index].character_id),
                .name = data->roles.items[bot->role_index].name,
                .name_size = mano_text_length(
                    data->roles.items[bot->role_index].name,
                    sizeof(data->roles.items[bot->role_index].name))};

            const mano_item_holder_identity_t holder = {
                .character_id = key.character_id,
                .character_id_size = key.character_id_size,
                .character_name = key.name,
                .character_name_size = key.name_size};

            mano_item_index_list_t indices = {0};

            if (mano_item_held_indices(data->items.items, data->items.count,
                                       &holder, &indices) == MANO_OK) {
                for (size_t item = 0U; item < indices.count; ++item) {
                    char *label = mano_bot_item_label(
                        &data->items.items[indices.items[item]]);

                    if (label != NULL) {
                        MANO_NET_LIST_PUSH(&situation.held_items, label);
                    }
                }

                free(indices.items);
            }
        } else {
            const mano_item_holder_identity_t holder = {
                .uuid = bot->player_uuid != NULL ? bot->player_uuid : "",
                .uuid_size =
                    bot->player_uuid != NULL ? strlen(bot->player_uuid) : 0U,
                .nickname = bot->info.nickname,
                .nickname_size = mano_text_length(bot->info.nickname,
                                                  sizeof(bot->info.nickname)),
                .character_name =
                    bot->character_name != NULL ? bot->character_name : "",
                .character_name_size = bot->character_name != NULL
                                           ? strlen(bot->character_name)
                                           : 0U};

            mano_item_index_list_t indices = {0};

            if (mano_item_held_indices(data->items.items, data->items.count,
                                       &holder, &indices) == MANO_OK) {
                for (size_t item = 0U; item < indices.count; ++item) {
                    char *label = mano_bot_item_label(
                        &data->items.items[indices.items[item]]);

                    if (label != NULL) {
                        MANO_NET_LIST_PUSH(&situation.held_items, label);
                    }
                }

                free(indices.items);
            }
        }
    }

    const mano_uint32_list_t floors =
        mano_bot_item_floor_ids(&data->items, bot->info.scene);

    for (size_t index = 0U; index < floors.count; ++index) {
        const mano_item_definition_t *entry =
            mano_bot_item_find_definition(&data->items, floors.items[index]);

        if (entry == NULL) {
            continue;
        }

        char *label = mano_bot_item_label(entry);

        if (label != NULL) {
            MANO_NET_LIST_PUSH(&situation.floor_items, label);
        }
    }

    free(floors.items);

    if (bot->memo != NULL) {
        situation.memo = mano_net_str_dup(bot->memo, strlen(bot->memo));
    }

    char *prompt = mano_bot_situational_prompt(&situation);
    mano_bot_situation_destroy(&situation);

    if (prompt == NULL) {
        return MANO_ERR_INVALID;
    }

    const size_t before = bot->context.count;

    mano_bot_context_push(bot, MANO_BOT_ENTRY_KIND_SITUATIONAL, "", 0U, prompt,
                          strlen(prompt));

    free(prompt);
    if (bot->context.count > before) {
        return MANO_OK;
    }

    return MANO_ERR_INVALID;
}
