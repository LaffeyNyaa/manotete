#include "manotete/game/recording/library.h"

#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/recording/library_worker.h"
#include "manotete/game/recording/recording_text.h"

typedef struct queued_operation {
    mano_operation_kind_t kind;
    char *directory;
    char *name;
    char *target;
    mano_recording_text_list_t protected_directories;
} queued_operation_t;

typedef struct scan_job {
    atomic_bool finished;
    bool ok;
    char *root;
    mano_recording_info_list_t entries;
} scan_job_t;

struct mano_library {
    char *root;
    mano_task_pool_t *workers;
    mano_recording_info_list_t entries;
    queued_operation_t *queue;
    size_t queue_count;
    size_t queue_capacity;
    mano_library_result_t *results;
    size_t result_count;
    size_t result_capacity;
    scan_job_t *active_scan;
    mano_mutation_job_t *active_mutation;
    bool in_flight;
    bool scan_pending;
    bool changed;
};

static void queued_operation_destroy(queued_operation_t *operation) {
    free(operation->directory);
    free(operation->name);
    free(operation->target);
    mano_recording_text_list_destroy(&operation->protected_directories);
    memset(operation, 0, sizeof(*operation));
}

static void scan_job_destroy(scan_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->root);
    mano_recording_info_list_destroy(&job->entries);
    free(job);
}

static void push_result(mano_library_t *library, bool ok, char *message) {
    if (library->result_count == library->result_capacity) {
        size_t next =
            library->result_capacity == 0U ? 8U : library->result_capacity * 2U;

        mano_library_result_t *results =
            realloc(library->results, next * sizeof(*results));

        if (results == NULL) {
            free(message);
            return;
        }

        library->results = results;
        library->result_capacity = next;
    }

    library->results[library->result_count++] =
        (mano_library_result_t){true, ok, message};
}

static bool queue_push(mano_library_t *library,
                       const queued_operation_t *operation) {
    if (library->queue_count == library->queue_capacity) {
        size_t next =
            library->queue_capacity == 0U ? 8U : library->queue_capacity * 2U;

        queued_operation_t *queue =
            realloc(library->queue, next * sizeof(*queue));

        if (queue == NULL) {
            return false;
        }

        library->queue = queue;
        library->queue_capacity = next;
    }

    library->queue[library->queue_count++] = *operation;
    return true;
}

static queued_operation_t queue_pop(mano_library_t *library) {
    queued_operation_t first = library->queue[0];

    memmove(library->queue, library->queue + 1,
            (library->queue_count - 1U) * sizeof(*library->queue));

    --library->queue_count;
    return first;
}

static bool entries_differ(const mano_recording_info_list_t *left,
                           const mano_recording_info_list_t *right) {
    if (left->count != right->count) {
        return true;
    }

    for (size_t index = 0; index < left->count; ++index) {
        const mano_recording_info_t *a = &left->items[index];
        const mano_recording_info_t *b = &right->items[index];

        const char *ae = a->error == NULL ? "" : a->error;
        const char *be = b->error == NULL ? "" : b->error;

        if (strcmp(a->directory == NULL ? "" : a->directory,
                   b->directory == NULL ? "" : b->directory) != 0 ||
            strcmp(a->name == NULL ? "" : a->name,
                   b->name == NULL ? "" : b->name) != 0 ||
            a->playable != b->playable || strcmp(ae, be) != 0 ||
            a->meta.start_ms != b->meta.start_ms ||
            a->meta.recovered != b->meta.recovered) {
            return true;
        }
    }

    return false;
}

static void scan_work(void *context) {
    scan_job_t *job = (scan_job_t *)context;
    job->entries = mano_library_ops_scan_root(job->root, strlen(job->root));
    atomic_store(&job->finished, true);
}

static void mutation_work(void *context) {
    mano_mutation_job_t *job = (mano_mutation_job_t *)context;
    mano_library_ops_run_mutation(job->root, strlen(job->root), job);
    atomic_store(&job->finished, true);
}

static bool submit_scan(mano_library_t *library) {
    scan_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return false;
    }

    atomic_init(&job->finished, false);
    job->ok = true;
    job->root = malloc(strlen(library->root) + 1U);

    if (job->root == NULL) {
        free(job);
        return false;
    }

    memcpy(job->root, library->root, strlen(library->root) + 1U);
    library->active_scan = job;
    library->in_flight = true;
    library->scan_pending = true;

    // The job is freed as soon as its finished flag is observed, and the shared
    // pool's done ring can still hold this job's entry at that point, so the
    // discard callback must not dereference the context.
    const mano_task_pool_job_t work = {scan_work, job};
    const mano_task_pool_job_t discard = {NULL, NULL};

    if (mano_task_pool_submit(library->workers, work, discard) != MANO_OK) {
        scan_job_destroy(library->active_scan);
        library->active_scan = NULL;
        library->in_flight = false;
        library->scan_pending = false;
        return false;
    }

    return true;
}

static bool submit_mutation(mano_library_t *library,
                            const queued_operation_t *operation) {
    mano_mutation_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return false;
    }

    mano_mutation_job_init(job);
    job->type = operation->kind;

    const char *texts[4] = {library->root, operation->directory,
                            operation->name, operation->target};

    char **targets[4] = {&job->root, &job->directory, &job->name, &job->target};

    for (size_t index = 0; index < 4U; ++index) {
        if (texts[index] != NULL) {
            mano_text_result_t copy =
                mano_recording_text_copy(texts[index], strlen(texts[index]));

            if (copy.status != MANO_OK) {
                mano_mutation_job_destroy(job);
                return false;
            }

            *targets[index] = copy.text;
        }
    }

    if (mano_recording_text_list_clone(&job->protected_directories,
                                       &operation->protected_directories) !=
        MANO_OK) {
        mano_mutation_job_destroy(job);
        return false;
    }

    library->active_mutation = job;
    library->in_flight = true;

    const mano_task_pool_job_t work = {mutation_work, job};
    const mano_task_pool_job_t discard = {NULL, NULL};

    if (mano_task_pool_submit(library->workers, work, discard) != MANO_OK) {
        mano_text_result_t message =
            mano_library_fallback_message(operation->kind);

        push_result(library, false, message.text);
        mano_mutation_job_destroy(library->active_mutation);
        library->active_mutation = NULL;
        library->in_flight = false;
        return false;
    }

    return true;
}

static void start_next(mano_library_t *library) {
    while (!library->in_flight && library->queue_count != 0U) {
        queued_operation_t operation = queue_pop(library);

        bool submitted = operation.kind == MANO_OPERATION_KIND_SCAN
                             ? submit_scan(library)
                             : submit_mutation(library, &operation);

        queued_operation_destroy(&operation);

        if (submitted) {
            return;
        }
    }
}

static void replace_entries(mano_library_t *library,
                            mano_recording_info_list_t *next) {
    if (!library->changed && entries_differ(&library->entries, next)) {
        library->changed = true;
    }

    mano_recording_info_list_destroy(&library->entries);
    library->entries = *next;
    memset(next, 0, sizeof(*next));
}

static void collect(mano_library_t *library) {
    if (library->active_scan != NULL) {
        if (!atomic_load(&library->active_scan->finished)) {
            return;
        }

        while (mano_task_pool_poll(library->workers)) {
        }

        if (library->active_scan->ok) {
            replace_entries(library, &library->active_scan->entries);
        }

        scan_job_destroy(library->active_scan);
        library->active_scan = NULL;
        library->in_flight = false;
        library->scan_pending = false;
        start_next(library);
        return;
    }

    if (library->active_mutation == NULL ||
        !atomic_load(&library->active_mutation->finished)) {
        return;
    }

    while (mano_task_pool_poll(library->workers)) {
    }

    if (library->active_mutation->refreshed) {
        replace_entries(library, &library->active_mutation->entries);
    }

    if (library->active_mutation->type != MANO_OPERATION_KIND_PRUNE_SHORT) {
        bool ok = library->active_mutation->ok;

        if (ok) {
            push_result(library, true, NULL);
        } else {
            char *message = NULL;

            if (library->active_mutation->error != NULL) {
                mano_text_result_t copy = mano_recording_text_copy(
                    library->active_mutation->error,
                    strlen(library->active_mutation->error));

                if (copy.status == MANO_OK) {
                    message = copy.text;
                }
            }

            if (message == NULL) {
                mano_text_result_t fallback = mano_library_fallback_message(
                    library->active_mutation->type);

                message = fallback.text;
            }

            push_result(library, false, message);
        }
    }

    mano_mutation_job_destroy(library->active_mutation);
    library->active_mutation = NULL;
    library->in_flight = false;
    start_next(library);
}

static void enqueue(mano_library_t *library, mano_operation_kind_t kind,
                    size_t index, const char *target, size_t target_size) {
    queued_operation_t operation = {0};
    operation.kind = kind;

    if (kind != MANO_OPERATION_KIND_IMPORT &&
        kind != MANO_OPERATION_KIND_SCAN &&
        kind != MANO_OPERATION_KIND_PRUNE_SHORT) {
        if (index >= library->entries.count) {
            mano_text_result_t message = mano_recording_text_localized(
                "recordingErrorOpen", sizeof("recordingErrorOpen") - 1U);

            push_result(library, false, message.text);
            return;
        }

        const mano_recording_info_t *entry = &library->entries.items[index];

        if (entry->directory != NULL) {
            operation.directory = malloc(strlen(entry->directory) + 1U);

            if (operation.directory != NULL) {
                memcpy(operation.directory, entry->directory,
                       strlen(entry->directory) + 1U);
            }
        }

        if (entry->name != NULL) {
            operation.name = malloc(strlen(entry->name) + 1U);

            if (operation.name != NULL) {
                memcpy(operation.name, entry->name, strlen(entry->name) + 1U);
            }
        }

        if (operation.directory == NULL || operation.name == NULL) {
            queued_operation_destroy(&operation);
            return;
        }
    }

    if (target != NULL && target_size != 0U) {
        operation.target = malloc(target_size + 1U);

        if (operation.target != NULL) {
            memcpy(operation.target, target, target_size);
            operation.target[target_size] = '\0';
        }
    }

    if (queue_push(library, &operation)) {
        start_next(library);
    } else {
        queued_operation_destroy(&operation);
    }
}

mano_library_t *mano_library_create(const char *root, size_t root_size,
                                    mano_task_pool_t *workers) {
    if (root == NULL || workers == NULL) {
        return NULL;
    }

    mano_library_t *library = calloc(1U, sizeof(*library));

    if (library == NULL) {
        return NULL;
    }

    library->workers = workers;
    library->root = malloc(root_size + 1U);

    if (library->root == NULL) {
        free(library);
        return NULL;
    }

    memcpy(library->root, root, root_size);
    library->root[root_size] = '\0';
    return library;
}

void mano_library_destroy(mano_library_t *library) {
    if (library == NULL) {
        return;
    }

    free(library->root);
    mano_recording_info_list_destroy(&library->entries);

    for (size_t index = 0; index < library->queue_count; ++index) {
        queued_operation_destroy(&library->queue[index]);
    }

    free(library->queue);

    for (size_t index = 0; index < library->result_count; ++index) {
        mano_library_result_destroy(&library->results[index]);
    }

    free(library->results);

    // A worker may still be filling the in-flight job; the pool outlives the
    // library, so wait for the completion flag before releasing it.
    if (library->active_scan != NULL) {
        while (!atomic_load(&library->active_scan->finished)) {
            thrd_yield();
        }

        scan_job_destroy(library->active_scan);
    }

    if (library->active_mutation != NULL) {
        while (!atomic_load(&library->active_mutation->finished)) {
            thrd_yield();
        }

        mano_mutation_job_destroy(library->active_mutation);
    }

    free(library);
}

void mano_library_result_destroy(mano_library_result_t *result) {
    if (result == NULL) {
        return;
    }

    free(result->message);
    result->message = NULL;
}

void mano_library_refresh(mano_library_t *library) {
    if (library != NULL && !library->scan_pending) {
        queued_operation_t operation = {0};
        operation.kind = MANO_OPERATION_KIND_SCAN;

        if (queue_push(library, &operation)) {
            start_next(library);
        }
    }
}

void mano_library_rename(mano_library_t *library, size_t index,
                         const char *new_name, size_t new_name_size) {
    if (library != NULL) {
        enqueue(library, MANO_OPERATION_KIND_RENAME, index, new_name,
                new_name_size);
    }
}

void mano_library_remove(mano_library_t *library, size_t index) {
    if (library != NULL) {
        enqueue(library, MANO_OPERATION_KIND_REMOVE, index, NULL, 0U);
    }
}

void mano_library_import_package(mano_library_t *library, const char *source,
                                 size_t source_size) {
    if (library != NULL) {
        enqueue(library, MANO_OPERATION_KIND_IMPORT, 0U, source, source_size);
    }
}

void mano_library_export_package(mano_library_t *library, size_t index,
                                 const char *destination,
                                 size_t destination_size) {
    if (library != NULL) {
        enqueue(library, MANO_OPERATION_KIND_EXPORT, index, destination,
                destination_size);
    }
}

void mano_library_prune_short(
    mano_library_t *library,
    const mano_recording_text_list_t *protected_directories) {
    if (library == NULL) {
        return;
    }

    queued_operation_t operation = {0};
    operation.kind = MANO_OPERATION_KIND_PRUNE_SHORT;

    if (protected_directories != NULL &&
        mano_recording_text_list_clone(&operation.protected_directories,
                                       protected_directories) != MANO_OK) {
        return;
    }

    if (queue_push(library, &operation)) {
        start_next(library);
    } else {
        queued_operation_destroy(&operation);
    }
}

void mano_library_update(mano_library_t *library) {
    if (library == NULL) {
        return;
    }

    if (!library->in_flight) {
        start_next(library);
        return;
    }

    collect(library);
}

bool mano_library_busy(const mano_library_t *library) {
    return library != NULL &&
           (library->in_flight || library->queue_count != 0U);
}

bool mano_library_scanning(const mano_library_t *library) {
    return library != NULL && library->scan_pending;
}

const mano_recording_info_list_t *
mano_library_entries(const mano_library_t *library) {
    return library == NULL ? NULL : &library->entries;
}

bool mano_library_consume_changed(mano_library_t *library) {
    if (library == NULL || !library->changed) {
        return false;
    }

    library->changed = false;
    return true;
}

mano_library_result_t mano_library_take_result(mano_library_t *library) {
    if (library == NULL || library->result_count == 0U) {
        return (mano_library_result_t){false, false, NULL};
    }

    mano_library_result_t result = library->results[0];

    memmove(library->results, library->results + 1,
            (library->result_count - 1U) * sizeof(*library->results));

    --library->result_count;
    return result;
}
