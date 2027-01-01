#include "manotete/game/net/server_bots_call.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_client.h"
#include "manotete/game/data/map.h"
#include "manotete/game/net/bot_brain.h"
#include "manotete/game/net/bot_item_outcome.h"
#include "manotete/game/net/bot_reply_transcript.h"
#include "manotete/game/net/net_collections.h"
#include "manotete/game/net/net_util.h"
#include "manotete/game/net/server.h"
#include "manotete/game/net/server_bot_ops.h"
#include "manotete/game/net/server_bots_context.h"
#include "manotete/game/net/server_bots_private.h"
#include "manotete/game/net/server_bots_speech.h"
#include "manotete/game/net/server_bots_status.h"

typedef struct bot_call_job {
    mano_chat_options_t options;
    char *provider;
    char *model;
    char *key;
    mano_chat_message_t *messages;
    size_t message_count;
    mano_chat_tool_t *tools;
    size_t tool_count;
    mano_bot_call_result_t *pending;
} bot_call_job_t;

static void destroy_job(bot_call_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->provider);
    free(job->model);
    free(job->key);
    free(job->messages);
    mano_bot_tools_destroy(job->tools, job->tool_count);
    free(job);
}

static void release_job_pending(bot_call_job_t *job) {
    if (job != NULL) {
        mano_bot_call_result_destroy(job->pending);
    }
}

static void job_discard(void *context) {
    bot_call_job_t *job = context;

    if (job != NULL) {
        release_job_pending(job);
        destroy_job(job);
    }
}

static void set_job_failure(mano_bot_call_result_t *pending,
                            const char *error) {
    pending->failed = true;
    free(pending->error);

    pending->error =
        error != NULL ? mano_net_str_dup(error, strlen(error)) : NULL;
}

static void job_run(void *context) {
    bot_call_job_t *job = context;
    mano_chat_client_t *client = mano_chat_client_create();

    if (client == NULL) {
        set_job_failure(job->pending, "could not create chat client");
        atomic_store_explicit(&job->pending->done, true, memory_order_release);
        return;
    }

    mano_chat_parse_result_t parsed = mano_chat_client_complete(
        client, &job->options, job->messages, job->message_count, job->tools,
        job->tool_count, NULL, NULL);

    if (parsed.status != MANO_OK) {
        set_job_failure(job->pending, parsed.error);
        mano_chat_parse_result_destroy(&parsed);
    } else {
        job->pending->result = parsed.completion;

        if (parsed.completion.content == NULL &&
            parsed.completion.tool_calls.count == 0U) {
            char reason[160];

            const char *finish = parsed.completion.finish_reason != NULL
                                     ? parsed.completion.finish_reason
                                     : "unknown";

            const int length =
                snprintf(reason, sizeof(reason),
                         "empty reply (finish_reason=%s)", finish);

            if (length > 0) {
                set_job_failure(job->pending, reason);
            } else {
                set_job_failure(job->pending, "empty reply");
            }
        }
    }

    mano_chat_client_destroy(client);
    atomic_store_explicit(&job->pending->done, true, memory_order_release);
}

static mano_status_t copy_messages(bot_call_job_t *job,
                                   const mano_bot_message_list_t *messages) {
    if (messages->count == 0U) {
        return MANO_OK;
    }

    job->messages = calloc(messages->count, sizeof(*job->messages));

    if (job->messages == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U; index < messages->count; ++index) {
        const mano_bot_message_t *source = &messages->items[index];
        mano_chat_message_t *target = &job->messages[index];
        target->role = mano_bot_role_text(source->role);
        target->role_size = strlen(target->role);
        target->content = source->content != NULL ? source->content : "";
        target->content_size = strlen(target->content);

        target->tool_call_id =
            source->tool_call_id != NULL ? source->tool_call_id : NULL;

        target->tool_call_id_size =
            source->tool_call_id != NULL ? strlen(source->tool_call_id) : 0U;

        target->tool_calls = source->tool_calls.items;
        target->tool_call_count = source->tool_calls.count;
    }

    job->message_count = messages->count;
    return MANO_OK;
}

static mano_status_t
copy_compression_messages(bot_call_job_t *job,
                          const mano_bot_message_list_t *messages) {
    if (messages->count == 0U) {
        return MANO_OK;
    }

    mano_chat_message_t *transcript =
        calloc(messages->count, sizeof(*transcript));

    if (transcript == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U; index < messages->count; ++index) {
        const mano_bot_message_t *source = &messages->items[index];
        transcript[index].role = mano_bot_role_text(source->role);
        transcript[index].role_size = strlen(transcript[index].role);

        transcript[index].content =
            source->content != NULL ? source->content : "";

        transcript[index].content_size = strlen(transcript[index].content);
        transcript[index].tool_call_id = source->tool_call_id;

        transcript[index].tool_call_id_size =
            source->tool_call_id != NULL ? strlen(source->tool_call_id) : 0U;
    }

    mano_chat_message_t out[2];
    memset(out, 0, sizeof(out));

    const size_t count =
        mano_bot_compression_messages(transcript, messages->count, out);

    free(transcript);

    if (count == 0U) {
        return MANO_ERR_ALLOC;
    }

    job->messages = calloc(count, sizeof(*job->messages));

    if (job->messages == NULL) {
        free((void *)out[1].content);
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U; index < count; ++index) {
        job->messages[index] = out[index];
    }

    job->message_count = count;
    return MANO_OK;
}

mano_status_t mano_bot_start_call(mano_server_bots_t *controller,
                                  mano_server_bot_t *bot) {
    if (controller == NULL || bot == NULL || bot->call_running) {
        return MANO_ERR_INVALID;
    }

    const char *provider = NULL;
    const char *model = NULL;
    const char *key = NULL;
    mano_server_bots_private_credentials(controller, &provider, &model, &key);

    if (provider == NULL || model == NULL) {
        return MANO_ERR_INVALID;
    }

    if (bot->messages.count == 0U) {
        mano_bot_brain_prepare(bot, provider, model, key);
    }

    const bool compression = bot->compress_next;
    bot->compress_next = false;

    if (!compression && mano_bot_note_situation(controller, bot) != MANO_OK) {
        return MANO_ERR_INVALID;
    }

    mano_bot_fold_entries(bot);
    bot->pending = calloc(1U, sizeof(*bot->pending));

    if (bot->pending == NULL) {
        return MANO_ERR_INVALID;
    }

    atomic_init(&bot->pending->refs, 2);
    atomic_init(&bot->pending->done, false);

    bot_call_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        mano_bot_call_result_destroy(bot->pending);
        bot->pending = NULL;
        return MANO_ERR_INVALID;
    }

    job->pending = bot->pending;
    bot->pending->compression = compression;
    job->provider = mano_net_str_dup(provider, strlen(provider));
    job->model = mano_net_str_dup(model, strlen(model));
    job->key = key != NULL ? mano_net_str_dup(key, strlen(key)) : NULL;

    if (job->provider == NULL || job->model == NULL ||
        (key != NULL && job->key == NULL)) {
        release_job_pending(job);
        destroy_job(job);
        bot->pending = NULL;
        return MANO_ERR_INVALID;
    }

    const size_t provider_size = strlen(job->provider);
    const size_t model_size = strlen(job->model);

    job->options = (mano_chat_options_t){
        .provider = job->provider,
        .provider_size = provider_size,
        .model = job->model,
        .model_size = model_size,
        .api_key = job->key != NULL ? job->key : "",
        .api_key_size = job->key != NULL ? strlen(job->key) : 0U,
        .thinking = true,
        .thinking_budget = mano_bot_thinking_budget(job->model, model_size),
    };

    const bool copied = compression
                            ? copy_compression_messages(job, &bot->messages)
                            : copy_messages(job, &bot->messages);

    if (!copied) {
        release_job_pending(job);
        destroy_job(job);
        bot->pending = NULL;
        return MANO_ERR_INVALID;
    }

    if (!compression) {
        job->tools = mano_bot_round_tools(controller, bot, &job->tool_count);

        if (job->tool_count != 0U && job->tools == NULL) {
            release_job_pending(job);
            destroy_job(job);
            bot->pending = NULL;
            return MANO_ERR_INVALID;
        }
    }

    mano_task_pool_t *tasks = mano_server_bots_private_tasks(controller);

    if (tasks == NULL ||
        mano_task_pool_submit(tasks, (mano_task_pool_job_t){job_run, job},
                              (mano_task_pool_job_t){job_discard, job}) !=
            MANO_OK) {
        release_job_pending(job);
        destroy_job(job);
        bot->pending = NULL;
        return MANO_ERR_INVALID;
    }

    bot->call_running = true;
    bot->call_started_ticks = mano_net_ticks();
    bot->status = MANO_BOT_STATUS_THINKING;
    return MANO_OK;
}

static void destroy_action(mano_bot_action_t *action) {
    mano_bot_action_destroy(action);
}

static mano_status_t build_map(const mano_play_map_t *source, mano_map_t *map) {
    if (mano_map_init(map) != MANO_OK) {
        return MANO_ERR_INVALID;
    }

    if (source == NULL) {
        return MANO_OK;
    }

    for (size_t index = 0U; index < source->scenes.count; ++index) {
        const mano_play_scene_t *scene = &source->scenes.items[index];
        const char *name = scene->name != NULL ? scene->name : "";

        const int added = mano_map_scene_add(
            map, name, strlen(name),
            (mano_scene_placement_t){.position = {scene->position[0],
                                                  scene->position[1],
                                                  scene->position[2]},
                                     .yaw = scene->yaw});

        if (added < 0) {
            mano_map_destroy(map);
            return MANO_ERR_INVALID;
        }
    }

    for (size_t index = 0U; index < source->scenes.count; ++index) {
        const mano_play_scene_t *scene = &source->scenes.items[index];

        for (size_t edge = 0U; edge < scene->adjacent.count; ++edge) {
            const int32_t other = scene->adjacent.items[edge];

            if (other >= 0 && (size_t)other < source->scenes.count) {
                mano_map_scene_add_adjacent(map, index, (size_t)other);
            }
        }
    }

    return MANO_OK;
}

static void apply_transcript_reply(mano_server_bot_t *bot,
                                   const mano_chat_completion_t *result,
                                   const char *text, size_t text_size,
                                   const mano_bot_action_t *action) {
    (void)mano_bot_message_list_push_calls(&bot->messages, text, text_size,
                                           result->tool_calls.items,
                                           result->tool_calls.count);

    for (size_t index = 0U; index < result->tool_calls.count; ++index) {
        const char *content = index < action->results.count &&
                                      action->results.items[index] != NULL
                                  ? action->results.items[index]
                                  : "";

        (void)mano_bot_message_list_push(
            &bot->messages, MANO_BOT_ROLE_TOOL, content, strlen(content),
            result->tool_calls.items[index].id,
            result->tool_calls.items[index].id != NULL
                ? strlen(result->tool_calls.items[index].id)
                : 0U);
    }
}

void mano_bot_poll_calls(mano_server_bots_t *controller) {
    if (controller == NULL) {
        return;
    }

    mano_task_pool_t *tasks = mano_server_bots_private_tasks(controller);

    if (tasks != NULL) {
        (void)mano_task_pool_poll(tasks);
    }

    const uint64_t now = mano_net_ticks();
    mano_server_bot_list_t *bots = mano_server_bots_private_list(controller);

    for (size_t index = 0U; index < bots->count; ++index) {
        mano_server_bot_t *bot = &bots->items[index];

        if (!bot->call_running || bot->pending == NULL ||
            !atomic_load_explicit(&bot->pending->done, memory_order_acquire)) {
            continue;
        }

        mano_bot_collect_call(controller, bot, now);
    }
}

void mano_bot_discard_pending_call(mano_server_bot_t *bot) {
    if (bot == NULL) {
        return;
    }

    mano_bot_brain_detach(bot);
    bot->pending = NULL;
    bot->call_running = false;
    bot->compress_next = false;
}

static void note_compression_failed(mano_server_bot_t *bot) {
    const char *system = "";
    size_t system_size = 0U;

    if (bot->messages.count != 0U &&
        bot->messages.items[0].role == MANO_BOT_ROLE_SYSTEM &&
        bot->messages.items[0].content != NULL) {
        system = bot->messages.items[0].content;
        system_size = strlen(system);
    }

    mano_bot_note_compression_failure(bot, system, system_size);
}

void mano_bot_finish_compression(mano_server_bots_t *controller,
                                 mano_server_bot_t *bot,
                                 mano_bot_call_result_t *pending) {
    const char *text = pending->result.content;
    const size_t text_size = text != NULL ? strlen(text) : 0U;

    if (!mano_bot_text_valid_utf8(text, text_size) || text_size == 0U) {
        mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logBotsCompressionEmpty",
                              bot->character_name != NULL ? bot->character_name
                                                          : "");

        note_compression_failed(bot);
        return;
    }

    mano_bot_message_list_t rebuilt = {0};
    size_t tail_start = bot->messages.count;

    for (size_t index = bot->messages.count; index > 0U; --index) {
        if (bot->messages.items[index - 1U].role == MANO_BOT_ROLE_USER) {
            tail_start = index - 1U;
            break;
        }
    }

    if (bot->messages.count != 0U &&
        bot->messages.items[0].role == MANO_BOT_ROLE_SYSTEM) {
        const mano_bot_message_t *system = &bot->messages.items[0];

        (void)mano_bot_message_list_push(
            &rebuilt, MANO_BOT_ROLE_SYSTEM,
            system->content != NULL ? system->content : "",
            system->content != NULL ? strlen(system->content) : 0U, NULL, 0U);
    }

    char *summary = malloc(strlen("Conversation summary: ") + text_size + 1U);

    if (summary != NULL) {
        memcpy(summary,
               "Conversation summary: ", strlen("Conversation summary: "));

        memcpy(summary + strlen("Conversation summary: "), text, text_size);
        summary[strlen("Conversation summary: ") + text_size] = '\0';

        (void)mano_bot_message_list_push(&rebuilt, MANO_BOT_ROLE_USER, summary,
                                         strlen(summary), NULL, 0U);

        free(summary);
    }

    for (size_t index = tail_start; index < bot->messages.count; ++index) {
        const mano_bot_message_t *source = &bot->messages.items[index];

        (void)mano_bot_message_list_push(
            &rebuilt, (mano_bot_role_t)source->role,
            source->content != NULL ? source->content : "",
            source->content != NULL ? strlen(source->content) : 0U,
            source->tool_call_id,
            source->tool_call_id != NULL ? strlen(source->tool_call_id) : 0U);
    }

    mano_bot_message_list_destroy(&bot->messages);
    bot->messages = rebuilt;
    bot->compression_failures = 0U;
    bot->context_tokens = 0U;
    bot->cache_permille = 0U;

    mano_server_state_t *state = mano_server_bots_private_state(controller);

    if (state != NULL) {
        mano_server_bot_push_entry(state, bot, MANO_BOT_ENTRY_KIND_NOTICE, "",
                                   0U, "botsNoticeCompressed",
                                   strlen("botsNoticeCompressed"));
    }
}

void mano_bot_finish_normal(mano_server_bots_t *controller,
                            mano_server_bot_t *bot,
                            mano_bot_call_result_t *pending,
                            mano_bot_content_cleaning_t *cleaned,
                            mano_bot_action_t *action) {
    const mano_server_data_t *data = mano_server_bots_private_data(controller);

    if (cleaned->stripped) {
        mano_log_message_args(MANO_LOG_LEVEL_INFO, "logBotsThinkingStripped",
                              bot->character_name != NULL ? bot->character_name
                                                          : "");
    }

    mano_bot_apply_item_calls(controller, bot, action, data);

    if (action->memo_set) {
        free(bot->memo);

        bot->memo = action->memo != NULL
                        ? mano_net_str_dup(action->memo, strlen(action->memo))
                        : NULL;
    }

    if (action->tone_set) {
        bot->tone = (uint8_t)action->tone;
    }

    if (action->expression) {
        mano_bot_set_expression(controller, bot, action->expression_index);
    }

    const char *reply = cleaned->text != NULL ? cleaned->text : "";
    const size_t reply_size = strlen(reply);

    mano_bot_append_tool_traffic(bot, pending->result.tool_calls.items,
                                 pending->result.tool_calls.count, action);

    apply_transcript_reply(bot, &pending->result, reply, reply_size, action);

    uint32_t published = 0U;
    const bool speaks = action->speak && action->speech != NULL;

    if (speaks) {
        const mano_bot_speak_outcome_t outcome = mano_bot_speak(
            controller, bot, action->speech, strlen(action->speech), &published,
            action->preset, action->preset_index);

        if (published != 0U && action->move) {
            bot->pending_move = true;
            bot->pending_move_scene = action->scene;
            bot->pending_move_utterance = published;
        }

        if (outcome == MANO_BOT_SPEAK_BLOCKED ||
            outcome == MANO_BOT_SPEAK_COOLDOWN) {
            mano_server_state_t *state =
                mano_server_bots_private_state(controller);

            if (state != NULL) {
                mano_server_bot_push_entry(
                    state, bot, MANO_BOT_ENTRY_KIND_NOTICE, "", 0U,
                    "botsNoticeRefused", strlen("botsNoticeRefused"));
            }
        }
    }

    if (action->move && !bot->pending_move) {
        bot->pending_move = true;
        bot->pending_move_scene = action->scene;
        bot->pending_move_utterance = 0U;
    }

    if (!bot->pending_move &&
        (action->noop || (pending->result.tool_calls.count == 0U && !speaks))) {
        bot->next_call_ticks =
            mano_net_ticks() + 3ULL * MANO_BOT_CALL_INTERVAL_MS;
    }
}

void mano_bot_collect_call(mano_server_bots_t *controller,
                           mano_server_bot_t *bot, uint64_t now) {
    if (controller == NULL || bot == NULL || bot->pending == NULL) {
        return;
    }

    mano_bot_call_result_t *pending = bot->pending;
    bot->pending = NULL;
    bot->call_running = false;
    bot->status = MANO_BOT_STATUS_JOINED;
    bot->next_call_ticks = now + MANO_BOT_CALL_INTERVAL_MS;

    const bool compression = pending->compression;

    if (pending->failed) {
        mano_bot_log_call_failure(
            bot, pending->error,
            pending->error != NULL ? strlen(pending->error) : 0U);

        if (compression) {
            note_compression_failed(bot);
        }

        mano_bot_call_result_destroy(pending);
        return;
    }

    if (compression) {
        mano_bot_record_usage(bot, &pending->result.usage);
        mano_bot_finish_compression(controller, bot, pending);
        mano_bot_call_result_destroy(pending);
        return;
    }

    mano_bot_record_usage(bot, &pending->result.usage);

    const char *content = pending->result.content;
    const size_t content_size = content != NULL ? strlen(content) : 0U;

    mano_bot_content_cleaning_t cleaned =
        mano_bot_sanitize_content(content, content_size);

    const char *reply = cleaned.text != NULL ? cleaned.text : "";
    const size_t reply_size = strlen(reply);

    if (reply_size == 0U && pending->result.tool_calls.count == 0U) {
        char reason[160];

        const char *finish = pending->result.finish_reason != NULL
                                 ? pending->result.finish_reason
                                 : "unknown";

        (void)snprintf(reason, sizeof(reason), "empty reply (finish_reason=%s)",
                       finish);

        mano_bot_log_call_failure(bot, reason, strlen(reason));
        mano_bot_content_cleaning_destroy(&cleaned);
        mano_bot_call_result_destroy(pending);
        return;
    }

    const mano_server_data_t *data = mano_server_bots_private_data(controller);
    mano_map_t map;

    const bool has_map = build_map(
        data != NULL && data->room != NULL ? &data->room->map : NULL, &map);

    const char *preset_names[MANO_MAX_PRESETS];
    size_t preset_count = 0U;

    for (size_t index = 0U;
         index < bot->parsed.presets.count && preset_count < MANO_MAX_PRESETS;
         ++index) {
        if (bot->parsed.presets.items[index].name != NULL) {
            preset_names[preset_count++] =
                bot->parsed.presets.items[index].name;
        }
    }

    const mano_bot_repertoire_t repertoire = {
        .expressions = {.items = bot->expressions,
                        .count = bot->expressions_count},
        .presets = {.items = (char **)preset_names, .count = preset_count},
    };

    mano_bot_action_t action = mano_bot_apply_tool_calls(
        &pending->result.tool_calls, has_map ? &map : NULL, bot->info.scene,
        &repertoire);

    if (has_map) {
        mano_map_destroy(&map);
    }

    if (reply_size != 0U && !action.preset && action.speech == NULL) {
        action.speech = mano_net_str_dup(reply, reply_size);
    }

    if (action.preset && action.preset_index < preset_count) {
        const mano_bot_preset_data_t *preset =
            &bot->parsed.presets.items[action.preset_index];

        if (preset->text != NULL) {
            free(action.speech);

            action.speech =
                mano_net_str_dup(preset->text, strlen(preset->text));

            action.speak = true;
        }
    }

    if (action.speech != NULL && action.speech[0] != '\0') {
        action.speak = true;
    }

    mano_bot_finish_normal(controller, bot, pending, &cleaned, &action);
    destroy_action(&action);
    mano_bot_content_cleaning_destroy(&cleaned);
    mano_bot_call_result_destroy(pending);

    if (bot->context_tokens != 0U &&
        mano_bot_context_needs_compression(bot->context_tokens) &&
        bot->compression_failures < 3U) {
        bot->compress_next = true;
        bot->status = MANO_BOT_STATUS_THINKING;
        (void)mano_bot_start_call(controller, bot);
    }
}

void mano_bot_apply_reply(mano_server_bots_t *controller,
                          mano_server_bot_t *bot,
                          const mano_bot_action_t *action) {
    if (controller == NULL || bot == NULL || action == NULL) {
        return;
    }

    if (action->move) {
        bot->pending_move = true;
        bot->pending_move_scene = action->scene;
        bot->pending_move_utterance = 0U;
    }

    if (action->tone_set) {
        bot->tone = (uint8_t)action->tone;
    }

    if (action->memo_set) {
        free(bot->memo);

        bot->memo = action->memo != NULL
                        ? mano_net_str_dup(action->memo, strlen(action->memo))
                        : NULL;
    }

    if (action->speak && action->speech != NULL) {
        uint32_t published = 0U;

        const mano_bot_speak_outcome_t outcome = mano_bot_speak(
            controller, bot, action->speech, strlen(action->speech), &published,
            action->preset, action->preset_index);

        if (outcome == MANO_BOT_SPEAK_DELIVERED && published != 0U) {
            bot->pending_move_utterance = published;
        }
    }

    if (!action->move) {
        bot->next_call_ticks = mano_net_ticks() + MANO_BOT_CALL_INTERVAL_MS;
    }
}
