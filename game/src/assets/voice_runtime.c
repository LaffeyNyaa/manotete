#include "manotete/game/assets/voice_runtime.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/term.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/assets/voice_runtime_resources.h"

enum { MANO_ASSET_VOICE_INITIAL_CAPACITY = 8U };

typedef struct str_list {
    char **items;
    size_t count;
    size_t capacity;
} str_list_t;

struct mano_asset_voice_runtime {
    mtx_t mutex;
    cnd_t condition;
    thrd_t loader;
    thrd_t worker;
    bool loader_started;
    bool worker_started;
    mano_asset_voice_runtime_thread_fn_t loader_fn;
    mano_asset_voice_runtime_thread_fn_t worker_fn;
    mano_bridge_t *inference;
    mano_dashscope_client_t *online_client;
    atomic_bool cancelled;
    bool load_translation;
    bool mt_online;
    bool local_loading;
    bool stopping;
    bool preparing;
    mano_asset_voice_state_t state;
    mano_asset_voice_phase_t phase;
    mano_asset_voice_online_config_t online_config;
    mano_asset_voice_id_map_t voice_ids;
    mano_asset_voice_request_t *requests;
    size_t request_head;
    size_t request_count;
    size_t request_capacity;
    str_list_t prepares;
    size_t prepare_head;
    mano_asset_voice_chunk_t *results;
    size_t result_head;
    size_t result_count;
    size_t result_capacity;
    mano_asset_voice_status_event_t *statuses;
    size_t status_count;
    size_t status_capacity;
    str_list_t settled;
    str_list_t failures;
    char *failure_reason;
    uint32_t next_utterance;
};

static bool grow_array(void **items, size_t *capacity, size_t needed,
                       size_t element_size) {
    if (needed <= *capacity) {
        return true;
    }

    size_t next =
        *capacity == 0U ? MANO_ASSET_VOICE_INITIAL_CAPACITY : *capacity * 2U;

    while (next < needed) {
        next *= 2U;
    }

    if (next > (SIZE_MAX / element_size)) {
        return false;
    }

    void *block = realloc(*items, next * element_size);

    if (block == NULL) {
        return false;
    }

    *items = block;
    *capacity = next;
    return true;
}

static void clear_str_list(str_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

static bool str_list_has(const str_list_t *list, const char *path,
                         size_t path_size) {
    for (size_t index = 0U; index < list->count; ++index) {
        if (strlen(list->items[index]) == path_size &&
            memcmp(list->items[index], path, path_size) == 0) {
            return true;
        }
    }

    return false;
}

static bool str_list_add(str_list_t *list, const char *path, size_t path_size) {
    if (str_list_has(list, path, path_size)) {
        return true;
    }

    if (!grow_array((void **)&list->items, &list->capacity, list->count + 1U,
                    sizeof(*list->items))) {
        return false;
    }

    char *copy = mano_asset_voice_copy_text(path, path_size);

    if (copy == NULL) {
        return false;
    }

    list->items[list->count++] = copy;
    return true;
}

static int loader_trampoline(void *context) {
    mano_asset_voice_runtime_t *runtime = context;

    if (runtime->loader_fn != NULL) {
        runtime->loader_fn(runtime);
    }

    return 0;
}

static int worker_trampoline(void *context) {
    mano_asset_voice_runtime_t *runtime = context;

    if (runtime->worker_fn != NULL) {
        runtime->worker_fn(runtime);
    }

    return 0;
}

mano_asset_voice_runtime_t *mano_asset_voice_runtime_create(void) {
    mano_asset_voice_runtime_t *runtime = calloc(1U, sizeof(*runtime));

    if (runtime == NULL) {
        return NULL;
    }

    if (mtx_init(&runtime->mutex, mtx_plain) != thrd_success) {
        free(runtime);
        return NULL;
    }

    if (cnd_init(&runtime->condition) != thrd_success) {
        mtx_destroy(&runtime->mutex);
        free(runtime);
        return NULL;
    }

    runtime->online_client = mano_dashscope_client_create();
    atomic_init(&runtime->cancelled, false);
    runtime->state = MANO_ASSET_VOICE_STATE_FAILED;
    runtime->phase = MANO_ASSET_VOICE_PHASE_SPEECH;
    runtime->next_utterance = 1U;

    if (runtime->online_client == NULL) {
        cnd_destroy(&runtime->condition);
        mtx_destroy(&runtime->mutex);
        free(runtime);
        return NULL;
    }

    return runtime;
}

void mano_asset_voice_runtime_destroy(mano_asset_voice_runtime_t *runtime) {
    if (runtime == NULL) {
        return;
    }

    atomic_store(&runtime->cancelled, true);
    mano_asset_voice_runtime_lock(runtime);
    runtime->stopping = true;
    runtime->local_loading = false;
    mano_asset_voice_runtime_notify_all(runtime);
    mano_asset_voice_runtime_unlock(runtime);

    if (runtime->loader_started) {
        thrd_join(runtime->loader, NULL);
    }

    if (runtime->worker_started) {
        thrd_join(runtime->worker, NULL);
    }

    mano_bridge_destroy(runtime->inference);
    mano_dashscope_client_destroy(runtime->online_client);
    mano_asset_voice_online_config_destroy(&runtime->online_config);
    mano_asset_voice_id_map_destroy(&runtime->voice_ids);
    mano_asset_voice_runtime_clear_requests(runtime);
    free(runtime->requests);
    mano_asset_voice_runtime_clear_prepares(runtime);
    free(runtime->prepares.items);

    for (size_t index = 0U; index < runtime->result_count; ++index) {
        mano_asset_voice_chunk_destroy(
            &runtime->results[(runtime->result_head + index) %
                              runtime->result_capacity]);
    }

    free(runtime->results);
    free(runtime->statuses);
    clear_str_list(&runtime->settled);
    clear_str_list(&runtime->failures);
    free(runtime->failure_reason);
    cnd_destroy(&runtime->condition);
    mtx_destroy(&runtime->mutex);
    free(runtime);
}

void mano_asset_voice_runtime_lock(mano_asset_voice_runtime_t *runtime) {
    if (runtime != NULL) {
        mtx_lock(&runtime->mutex);
    }
}

void mano_asset_voice_runtime_unlock(mano_asset_voice_runtime_t *runtime) {
    if (runtime != NULL) {
        mtx_unlock(&runtime->mutex);
    }
}

void mano_asset_voice_runtime_wait(mano_asset_voice_runtime_t *runtime) {
    if (runtime != NULL) {
        cnd_wait(&runtime->condition, &runtime->mutex);
    }
}

void mano_asset_voice_runtime_notify_all(mano_asset_voice_runtime_t *runtime) {
    if (runtime != NULL) {
        cnd_broadcast(&runtime->condition);
    }
}

bool mano_asset_voice_runtime_start(
    mano_asset_voice_runtime_t *runtime, bool load_translation, bool mt_online,
    const mano_asset_voice_online_config_t *online_config, bool start_loader,
    mano_asset_voice_runtime_thread_fn_t loader,
    mano_asset_voice_runtime_thread_fn_t worker) {
    if (runtime == NULL || worker == NULL) {
        return false;
    }

    if (!mano_asset_voice_online_config_copy(&runtime->online_config,
                                             online_config)) {
        return false;
    }

    runtime->load_translation = load_translation;
    runtime->mt_online = mt_online;
    runtime->loader_fn = loader;
    runtime->worker_fn = worker;
    atomic_store(&runtime->cancelled, false);

    if (start_loader) {
        runtime->local_loading = true;
        runtime->phase = MANO_ASSET_VOICE_PHASE_TRANSLATION;
        runtime->state = MANO_ASSET_VOICE_STATE_LOADING;

        if (thrd_create(&runtime->loader, loader_trampoline, runtime) !=
            thrd_success) {
            runtime->local_loading = false;
            atomic_store(&runtime->cancelled, true);
            return false;
        }

        runtime->loader_started = true;
    } else {
        runtime->phase = MANO_ASSET_VOICE_PHASE_SPEECH;
        runtime->state = MANO_ASSET_VOICE_STATE_READY;
    }

    if (thrd_create(&runtime->worker, worker_trampoline, runtime) !=
        thrd_success) {
        atomic_store(&runtime->cancelled, true);
        runtime->local_loading = false;
        runtime->state = MANO_ASSET_VOICE_STATE_FAILED;
        mano_asset_voice_runtime_notify_all(runtime);
        return false;
    }

    runtime->worker_started = true;
    return true;
}

bool mano_asset_voice_runtime_is_cancelled(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL && atomic_load(&runtime->cancelled);
}

void mano_asset_voice_runtime_cancel(mano_asset_voice_runtime_t *runtime) {
    if (runtime != NULL) {
        atomic_store(&runtime->cancelled, true);
    }
}

bool mano_asset_voice_runtime_local_needed(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL && runtime->load_translation && !runtime->mt_online;
}

mano_asset_voice_state_t
mano_asset_voice_runtime_state(const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL ? runtime->state : MANO_ASSET_VOICE_STATE_FAILED;
}

void mano_asset_voice_runtime_set_state(mano_asset_voice_runtime_t *runtime,
                                        mano_asset_voice_state_t state) {
    if (runtime != NULL) {
        runtime->state = state;
    }
}

mano_asset_voice_phase_t
mano_asset_voice_runtime_phase(const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL ? runtime->phase : MANO_ASSET_VOICE_PHASE_SPEECH;
}

void mano_asset_voice_runtime_set_phase(mano_asset_voice_runtime_t *runtime,
                                        mano_asset_voice_phase_t phase) {
    if (runtime != NULL) {
        runtime->phase = phase;
    }
}

bool mano_asset_voice_runtime_stopping(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL && runtime->stopping;
}

void mano_asset_voice_runtime_set_stopping(mano_asset_voice_runtime_t *runtime,
                                           bool value) {
    if (runtime != NULL) {
        runtime->stopping = value;
    }
}

bool mano_asset_voice_runtime_local_loading(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL && runtime->local_loading;
}

void mano_asset_voice_runtime_set_local_loading(
    mano_asset_voice_runtime_t *runtime, bool value) {
    if (runtime != NULL) {
        runtime->local_loading = value;
    }
}

bool mano_asset_voice_runtime_preparing(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL && runtime->preparing;
}

void mano_asset_voice_runtime_set_preparing(mano_asset_voice_runtime_t *runtime,
                                            bool value) {
    if (runtime != NULL) {
        runtime->preparing = value;
    }
}

bool mano_asset_voice_runtime_load_translation(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL && runtime->load_translation;
}

bool mano_asset_voice_runtime_mt_online(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL && runtime->mt_online;
}

const mano_dashscope_client_t *mano_asset_voice_runtime_online_client(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL ? runtime->online_client : NULL;
}

const mano_asset_voice_online_config_t *mano_asset_voice_runtime_online_config(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL ? &runtime->online_config : NULL;
}

mano_bridge_t *
mano_asset_voice_runtime_inference(const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL ? runtime->inference : NULL;
}

void mano_asset_voice_runtime_set_inference(mano_asset_voice_runtime_t *runtime,
                                            mano_bridge_t *bridge) {
    if (runtime != NULL) {
        mano_bridge_destroy(runtime->inference);
        runtime->inference = bridge;
    }
}

mano_asset_voice_id_map_t *
mano_asset_voice_runtime_voice_ids(mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL ? &runtime->voice_ids : NULL;
}

uint32_t
mano_asset_voice_runtime_next_utterance(mano_asset_voice_runtime_t *runtime) {
    if (runtime == NULL) {
        return 0U;
    }

    return runtime->next_utterance++;
}

bool mano_asset_voice_runtime_push_request(
    mano_asset_voice_runtime_t *runtime,
    const mano_asset_voice_submission_t *submission) {
    if (runtime == NULL || submission == NULL ||
        runtime->request_count >= MANO_ASSET_VOICE_REQUEST_CAPACITY) {
        return false;
    }

    if (!grow_array((void **)&runtime->requests, &runtime->request_capacity,
                    runtime->request_head + runtime->request_count + 1U,
                    sizeof(*runtime->requests))) {
        return false;
    }

    mano_asset_voice_request_t request;

    if (!mano_asset_voice_request_from_submission(&request, submission)) {
        return false;
    }

    runtime->requests[runtime->request_head + runtime->request_count] = request;
    ++runtime->request_count;
    return true;
}

size_t mano_asset_voice_runtime_request_count(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL ? runtime->request_count : 0U;
}

bool mano_asset_voice_runtime_take_request(mano_asset_voice_runtime_t *runtime,
                                           mano_asset_voice_request_t *out) {
    if (runtime == NULL || out == NULL || runtime->request_count == 0U) {
        return false;
    }

    *out = runtime->requests[runtime->request_head];

    runtime->request_head =
        (runtime->request_head + 1U) % runtime->request_capacity;

    --runtime->request_count;
    return true;
}

void mano_asset_voice_runtime_clear_requests(
    mano_asset_voice_runtime_t *runtime) {
    if (runtime == NULL) {
        return;
    }

    for (size_t index = 0U; index < runtime->request_count; ++index) {
        mano_asset_voice_request_destroy(
            &runtime->requests[(runtime->request_head + index) %
                               runtime->request_capacity]);
    }

    runtime->request_head = 0U;
    runtime->request_count = 0U;
}

bool mano_asset_voice_runtime_push_prepare(mano_asset_voice_runtime_t *runtime,
                                           const char *path, size_t path_size) {
    if (runtime == NULL || path == NULL || path_size == 0U) {
        return false;
    }

    if (!grow_array((void **)&runtime->prepares.items,
                    &runtime->prepares.capacity,
                    runtime->prepare_head + runtime->prepares.count + 1U,
                    sizeof(*runtime->prepares.items))) {
        return false;
    }

    char *copy = mano_asset_voice_copy_text(path, path_size);

    if (copy == NULL) {
        return false;
    }

    runtime->prepares.items[runtime->prepares.count++] = copy;
    return true;
}

size_t mano_asset_voice_runtime_prepare_count(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL ? runtime->prepares.count - runtime->prepare_head
                           : 0U;
}

bool mano_asset_voice_runtime_take_prepare(mano_asset_voice_runtime_t *runtime,
                                           char **out) {
    if (runtime == NULL || out == NULL ||
        runtime->prepare_head >= runtime->prepares.count) {
        return false;
    }

    *out = runtime->prepares.items[runtime->prepare_head++];

    if (runtime->prepare_head == runtime->prepares.count) {
        runtime->prepare_head = 0U;
        runtime->prepares.count = 0U;
    }

    return true;
}

void mano_asset_voice_runtime_clear_prepares(
    mano_asset_voice_runtime_t *runtime) {
    if (runtime == NULL) {
        return;
    }

    for (size_t index = runtime->prepare_head; index < runtime->prepares.count;
         ++index) {
        free(runtime->prepares.items[index]);
    }

    runtime->prepare_head = 0U;
    runtime->prepares.count = 0U;
}

bool mano_asset_voice_runtime_push_result(mano_asset_voice_runtime_t *runtime,
                                          mano_asset_voice_chunk_t *chunk) {
    if (runtime == NULL || chunk == NULL) {
        return false;
    }

    if (!grow_array((void **)&runtime->results, &runtime->result_capacity,
                    runtime->result_head + runtime->result_count + 1U,
                    sizeof(*runtime->results))) {
        return false;
    }

    runtime->results[runtime->result_head + runtime->result_count] = *chunk;
    ++runtime->result_count;
    return true;
}

bool mano_asset_voice_runtime_pop_result(mano_asset_voice_runtime_t *runtime,
                                         mano_asset_voice_chunk_t *out) {
    if (runtime == NULL || out == NULL || runtime->result_count == 0U) {
        return false;
    }

    *out = runtime->results[runtime->result_head];

    runtime->result_head =
        (runtime->result_head + 1U) % runtime->result_capacity;

    --runtime->result_count;
    return true;
}

void mano_asset_voice_runtime_push_status(
    mano_asset_voice_runtime_t *runtime,
    const mano_asset_voice_status_event_t *event) {
    if (runtime == NULL || event == NULL) {
        return;
    }

    if (runtime->status_count == MANO_ASSET_VOICE_STATUS_CAPACITY) {
        memmove(&runtime->statuses[0], &runtime->statuses[1],
                (runtime->status_count - 1U) * sizeof(*runtime->statuses));

        --runtime->status_count;
    }

    if (!grow_array((void **)&runtime->statuses, &runtime->status_capacity,
                    runtime->status_count + 1U, sizeof(*runtime->statuses))) {
        return;
    }

    runtime->statuses[runtime->status_count++] = *event;
}

bool mano_asset_voice_runtime_pop_status(mano_asset_voice_runtime_t *runtime,
                                         mano_asset_voice_status_event_t *out) {
    if (runtime == NULL || out == NULL || runtime->status_count == 0U) {
        return false;
    }

    *out = runtime->statuses[0];

    memmove(&runtime->statuses[0], &runtime->statuses[1],
            (runtime->status_count - 1U) * sizeof(*runtime->statuses));

    --runtime->status_count;
    return true;
}

bool mano_asset_voice_runtime_settled_has(
    const mano_asset_voice_runtime_t *runtime, const char *path,
    size_t path_size) {
    return runtime != NULL && str_list_has(&runtime->settled, path, path_size);
}

void mano_asset_voice_runtime_settled_add(mano_asset_voice_runtime_t *runtime,
                                          const char *path, size_t path_size) {
    if (runtime != NULL) {
        (void)str_list_add(&runtime->settled, path, path_size);
    }
}

void mano_asset_voice_runtime_settled_clear(
    mano_asset_voice_runtime_t *runtime) {
    if (runtime != NULL) {
        clear_str_list(&runtime->settled);
    }
}

bool mano_asset_voice_runtime_failures_has(
    const mano_asset_voice_runtime_t *runtime, const char *path,
    size_t path_size) {
    return runtime != NULL && str_list_has(&runtime->failures, path, path_size);
}

bool mano_asset_voice_runtime_failures_add(mano_asset_voice_runtime_t *runtime,
                                           const char *path, size_t path_size,
                                           const char *reason) {
    if (runtime == NULL || str_list_has(&runtime->failures, path, path_size)) {
        return false;
    }

    if (!str_list_add(&runtime->failures, path, path_size)) {
        return false;
    }

    free(runtime->failure_reason);

    runtime->failure_reason = mano_asset_voice_copy_text(
        reason, reason != NULL ? strlen(reason) : 0U);

    return runtime->failure_reason != NULL;
}

const char *mano_asset_voice_runtime_failure_reason(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL && runtime->failure_reason != NULL
               ? runtime->failure_reason
               : "";
}

size_t mano_asset_voice_runtime_failure_count(
    const mano_asset_voice_runtime_t *runtime) {
    return runtime != NULL ? runtime->failures.count : 0U;
}
