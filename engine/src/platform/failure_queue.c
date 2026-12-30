#include "manotete/engine/platform/failure_queue.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/text.h"

// The newest few failures are kept: a writer failing in a retry loop must not
// grow the queue without bound, while the dialog still sees the recent ones.
#define MAX_RECORDED_FAILURES 8U

struct mano_file_failure_queue {
    mtx_t mutex;
    mano_file_failure_record_t records[MAX_RECORDED_FAILURES];
    size_t count;
    size_t head;
    mano_file_failure_handler_t handler;
    void *handler_user;
};

// @return An owned NUL-terminated copy of `text`, or NULL when allocation or
// the argument check fails.

static void release_record(mano_file_failure_record_t *record) {
    free(record->path);
    free(record->detail);
    record->path = NULL;
    record->detail = NULL;
}

static bool make_record(mano_file_operation_t operation, const char *path,
                        size_t path_size, const char *detail,
                        size_t detail_size, mano_file_failure_record_t *out) {
    out->path = mano_text_duplicate(path, path_size);
    out->detail = mano_text_duplicate(detail, detail_size);

    if (out->path == NULL || out->detail == NULL) {
        release_record(out);
        return false;
    }

    out->operation = operation;
    return true;
}

// The key whose text the log sink localizes; it names the same message the
// game's dialog shows for this operation.
static const char *log_key(mano_file_operation_t operation) {
    switch (operation) {
    case MANO_FILE_OPERATION_WRITE:
        return "logFileWriteFailed";
    case MANO_FILE_OPERATION_REMOVE:
        return "logFileRemoveFailed";
    case MANO_FILE_OPERATION_MAKE_DIR:
        return "logFileMkdirFailed";
    case MANO_FILE_OPERATION_COPY:
        return "logFileCopyFailed";
    }

    return "logFileWriteFailed";
}

static void log_record(mano_file_operation_t operation, const char *path,
                       const char *detail) {
    // The template spells both placeholders `%s`, so it reads the record's own
    // NUL-terminated copies rather than the borrowed byte ranges.
    mano_log_message_args(MANO_LOG_LEVEL_ERROR, log_key(operation), path,
                          detail);
}

mano_file_failure_queue_t *mano_file_failure_queue_create(void) {
    mano_file_failure_queue_t *queue =
        calloc(1U, sizeof(mano_file_failure_queue_t));

    if (queue == NULL) {
        return NULL;
    }

    if (mtx_init(&queue->mutex, mtx_plain) != thrd_success) {
        free(queue);
        return NULL;
    }

    return queue;
}

void mano_file_failure_queue_destroy(mano_file_failure_queue_t *queue) {
    if (queue == NULL) {
        return;
    }

    for (size_t offset = 0U; offset < queue->count; ++offset) {
        release_record(
            &queue->records[(queue->head + offset) % MAX_RECORDED_FAILURES]);
    }

    mtx_destroy(&queue->mutex);
    free(queue);
}

// The process-wide queue lives behind one gate, so every thread reports into
// the same list the frame loop drains.
typedef struct mano_file_failure_queue_slot {
    once_flag once;
    mano_file_failure_queue_t *value;
} mano_file_failure_queue_slot_t;

static mano_file_failure_queue_slot_t *failure_queue_slot(void) {
    static mano_file_failure_queue_slot_t slot = {ONCE_FLAG_INIT, NULL};
    return &slot;
}

static void init_instance(void) {
    failure_queue_slot()->value = mano_file_failure_queue_create();
}

mano_file_failure_queue_t *mano_file_failure_queue_instance(void) {
    mano_file_failure_queue_slot_t *slot = failure_queue_slot();
    call_once(&slot->once, init_instance);
    return slot->value;
}

mano_status_t
mano_file_failure_queue_set_handler(mano_file_failure_queue_t *queue,
                                    mano_file_failure_handler_t handler,
                                    void *user) {
    if (queue == NULL) {
        return MANO_ERR_INVALID;
    }

    (void)mtx_lock(&queue->mutex);
    queue->handler = handler;
    queue->handler_user = user;
    (void)mtx_unlock(&queue->mutex);
    return MANO_OK;
}

mano_status_t
mano_file_failure_queue_handle(mano_file_failure_queue_t *queue,
                               const mano_file_failure_t *failure) {
    if (queue == NULL) {
        return MANO_ERR_INVALID;
    }

    if (failure == NULL) {
        return MANO_OK;
    }

    (void)mtx_lock(&queue->mutex);
    const mano_file_failure_handler_t handler = queue->handler;
    void *const user = queue->handler_user;
    (void)mtx_unlock(&queue->mutex);

    // The handler runs outside the gate so it may report into the same queue.
    if (handler != NULL) {
        handler(failure, user);
    }

    return MANO_OK;
}

mano_status_t mano_file_failure_queue_report(mano_file_failure_queue_t *queue,
                                             mano_file_operation_t operation,
                                             const char *path, size_t path_size,
                                             const char *detail,
                                             size_t detail_size) {
    if (queue == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_file_failure_record_t record;

    if (!make_record(operation, path, path_size, detail, detail_size,
                     &record)) {
        return MANO_ERR_ALLOC;
    }

    // The log call runs before the record enters the gate, so a slow log sink
    // cannot stall a writer holding the queue and no other thread can release
    // the copies while the sink reads them.
    log_record(operation, record.path, record.detail);

    (void)mtx_lock(&queue->mutex);

    if (queue->count >= MAX_RECORDED_FAILURES) {
        release_record(&queue->records[queue->head]);
        queue->head = (queue->head + 1U) % MAX_RECORDED_FAILURES;
        --queue->count;
    }

    queue->records[(queue->head + queue->count) % MAX_RECORDED_FAILURES] =
        record;

    ++queue->count;

    (void)mtx_unlock(&queue->mutex);

    return MANO_OK;
}

mano_status_t mano_file_failure_queue_take(mano_file_failure_queue_t *queue,
                                           mano_file_failure_record_t *out,
                                           bool *taken) {
    if (taken != NULL) {
        *taken = false;
    }

    if (queue == NULL) {
        return MANO_ERR_INVALID;
    }

    (void)mtx_lock(&queue->mutex);

    const bool empty = queue->count == 0U;
    mano_file_failure_record_t record = {0};

    if (!empty) {
        record = queue->records[queue->head];
        queue->records[queue->head].path = NULL;
        queue->records[queue->head].detail = NULL;
        queue->head = (queue->head + 1U) % MAX_RECORDED_FAILURES;
        --queue->count;
    }

    (void)mtx_unlock(&queue->mutex);

    if (empty) {
        return MANO_OK;
    }

    if (out != NULL) {
        *out = record;
    } else {
        release_record(&record);
    }

    if (taken != NULL) {
        *taken = true;
    }

    return MANO_OK;
}

void mano_file_failure_queue_handle_default(const mano_file_failure_t *failure,
                                            void *user) {
    (void)user;

    if (failure == NULL) {
        return;
    }

    mano_file_failure_queue_t *queue = mano_file_failure_queue_instance();

    if (queue == NULL) {
        return;
    }

    (void)mano_file_failure_queue_report(queue, failure->operation,
                                         failure->path, failure->path_size,
                                         failure->detail, failure->detail_size);
}
