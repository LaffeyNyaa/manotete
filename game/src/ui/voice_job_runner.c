#include "manotete/game/ui/voice_job_runner.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/online_api_dialog_types.h"
#include "manotete/game/ui/voice_completion_queue.h"

static char *mano_voice_dup(const char *text, size_t size) {
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size != 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return copy;
}

void mano_voice_call_destroy(mano_voice_call_t *call) {
    if (call == NULL) {
        return;
    }

    free(call->api_key);
    free(call->voice_id);
    free(call->screen);
    memset(call, 0, sizeof(*call));
}

static bool mano_voice_completion_push_id(mano_voice_completion_t *completion,
                                          const char *id, size_t size) {
    mano_text_list_t *list = &completion->voice_ids;

    if (list->count == list->capacity) {
        const size_t next = list->capacity == 0U ? 8U : list->capacity * 2U;
        char **grown = realloc(list->items, next * sizeof(*grown));

        if (grown == NULL) {
            return false;
        }

        list->items = grown;
        list->capacity = next;
    }

    char *copy = mano_voice_dup(id, size);

    if (copy == NULL) {
        return false;
    }

    list->items[list->count++] = copy;
    return true;
}

static void mano_voice_run_job(void *context) {
    mano_voice_call_t *call = context;
    mano_voice_completion_t completion = {0};

    completion.screen =
        mano_voice_dup(call->screen == NULL ? "" : call->screen,
                       call->screen == NULL ? 0U : strlen(call->screen));

    completion.session = call->session;
    completion.delete_operation = call->delete_operation;

    const size_t key_size = call->api_key == NULL ? 0U : strlen(call->api_key);
    const char *key = call->api_key == NULL ? "" : call->api_key;

    mano_dashscope_client_t *client = mano_dashscope_client_create();

    if (client != NULL) {
        if (call->delete_operation && call->delete_all_operation) {
            mano_dashscope_voice_list_result_t list =
                mano_dashscope_client_voice_list(client, key, key_size, "", 0U);

            if (list.status == MANO_OK) {
                for (size_t i = 0U; i < list.voices.count; ++i) {
                    const char *id = list.voices.items[i].voice_id;

                    if (id != NULL) {
                        (void)mano_dashscope_client_voice_delete(
                            client, key, key_size, id, strlen(id));
                    }
                }

                completion.ok = true;
            }

            mano_dashscope_voice_list_destroy(&list.voices);
        } else if (call->delete_operation) {
            const char *id = call->voice_id == NULL ? "" : call->voice_id;

            completion.ok =
                mano_dashscope_client_voice_delete(client, key, key_size, id,
                                                   strlen(id)) == MANO_OK;
        } else {
            mano_dashscope_voice_list_result_t list =
                mano_dashscope_client_voice_list(client, key, key_size, "", 0U);

            if (list.status == MANO_OK) {
                completion.ok = true;

                for (size_t i = 0U; i < list.voices.count; ++i) {
                    const char *id = list.voices.items[i].voice_id;

                    if (id == NULL || !mano_voice_completion_push_id(
                                          &completion, id, strlen(id))) {
                        completion.ok = false;
                        break;
                    }
                }
            }

            mano_dashscope_voice_list_destroy(&list.voices);
        }

        mano_dashscope_client_destroy(client);
    }

    (void)mano_voice_completion_queue_post(
        mano_voice_completion_queue_instance(), completion);

    mano_voice_call_destroy(call);
}

static char *mano_voice_job_dup(const char *text, size_t size) {
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size != 0U) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return copy;
}

static void mano_voice_job_discard(void *context) {
    mano_voice_call_destroy(context);
}

void mano_voice_job_runner_submit(mano_game_t *game,
                                  mano_online_voices_modal_t *voices,
                                  mano_voice_call_t call,
                                  const char *failure_key,
                                  size_t failure_key_size) {
    mano_task_pool_t *pool = mano_game_online_tasks(game);

    mano_voice_call_t *pending = calloc(1U, sizeof(*pending));

    if (pending == NULL) {
        mano_voice_call_destroy(&call);
        return;
    }

    *pending = call;
    call = (mano_voice_call_t){0};

    const bool accepted =
        pool != NULL &&
        mano_task_pool_submit(
            pool,
            (mano_task_pool_job_t){.run = mano_voice_run_job,
                                   .context = pending},
            (mano_task_pool_job_t){.run = mano_voice_job_discard,
                                   .context = pending}) == MANO_OK;

    if (!accepted) {
        const char *text = mano_locale_tr(mano_locale_instance(), failure_key,
                                          failure_key_size);

        mano_error_report_show(game, text, text == NULL ? 0U : strlen(text),
                               text, text == NULL ? 0U : strlen(text));

        mano_voice_call_destroy(pending);
        return;
    }

    if (voices == NULL) {
        return;
    }

    mano_online_voice_job_list_t *jobs = &voices->jobs;

    if (jobs->count == jobs->capacity) {
        const size_t next = jobs->capacity == 0U ? 8U : jobs->capacity * 2U;

        mano_online_voice_job_t *grown =
            realloc(jobs->items, next * sizeof(*grown));

        if (grown == NULL) {
            return;
        }

        jobs->items = grown;
        jobs->capacity = next;
    }

    const size_t api_size =
        pending->api_key == NULL ? 0U : strlen(pending->api_key);

    const size_t voice_size =
        pending->voice_id == NULL ? 0U : strlen(pending->voice_id);

    jobs->items[jobs->count] = (mano_online_voice_job_t){
        .api_key = mano_voice_job_dup(
            pending->api_key == NULL ? "" : pending->api_key, api_size),
        .voice_id = mano_voice_job_dup(
            pending->voice_id == NULL ? "" : pending->voice_id, voice_size),
        .delete_operation = pending->delete_operation,
        .delete_all_operation = pending->delete_all_operation,
        .wanted = true,
    };

    if (jobs->items[jobs->count].api_key == NULL ||
        jobs->items[jobs->count].voice_id == NULL) {
        free(jobs->items[jobs->count].api_key);
        free(jobs->items[jobs->count].voice_id);
        return;
    }

    ++jobs->count;
}
