#include "manotete/game/recording/capture_journal.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/capture_journal_characters.h"
#include "manotete/game/recording/definition_codec.h"
#include "manotete/game/recording/event.h"
#include "manotete/game/recording/journal.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_io.h"
#include "manotete/game/recording/recording_text.h"

#define MANO_CAPTURE_MAX_PENDING_EVENTS 256U
#define MANO_CAPTURE_MAX_PENDING_BYTES (64U * 1024U)
#define MANO_CAPTURE_MAX_CHARACTER_ATTEMPTS 3U

typedef struct mano_capture_journal_line {
    uint64_t time_ms;
    char *line;
    size_t line_size;
} mano_capture_journal_line_t;

typedef struct mano_capture_journal_line_list {
    mano_capture_journal_line_t *items;
    size_t count;
    size_t capacity;
} mano_capture_journal_line_list_t;

typedef struct mano_capture_job_ticket {
    atomic_bool settled;
} mano_capture_job_ticket_t;

typedef enum mano_capture_result_kind {
    MANO_CAPTURE_RESULT_FLUSH = 0,
    MANO_CAPTURE_RESULT_VOICE,
} mano_capture_result_kind_t;

typedef struct mano_capture_worker_result {
    mano_capture_result_kind_t type;
    bool ok;
    uint64_t time_ms;
    mano_recording_voice_event_t voice;
} mano_capture_worker_result_t;

typedef struct mano_capture_result_list {
    mano_capture_worker_result_t *items;
    size_t count;
    size_t capacity;
} mano_capture_result_list_t;

typedef struct mano_capture_work_context {
    mano_capture_work_t work;
    struct mano_capture_journal *journal;
    mano_capture_job_ticket_t *ticket;
} mano_capture_work_context_t;

typedef struct mano_capture_flush_context {
    struct mano_capture_journal *journal;
    mano_capture_journal_line_list_t *snapshot;
} mano_capture_flush_context_t;

struct mano_capture_journal {
    char *directory;
    char *events_path;
    mano_manifest_t meta;
    uint64_t last_event_time;
    uint64_t last_flush_ticks;
    bool has_events;
    bool flush_in_flight;
    size_t pending_bytes;
    mano_capture_journal_line_list_t pending;
    mano_capture_journal_line_list_t final_lines;
    int64_t final_end_ms;
    uint64_t final_fallback_duration_ms;

    SDL_Mutex *results_mutex;
    mano_capture_result_list_t results;

    mano_capture_character_writer_t *characters;

    atomic_size_t outstanding;
    atomic_bool finish_started;
    atomic_bool finish_requested;
    atomic_bool finalize_started;
    atomic_bool finished_flag;
    atomic_bool settle_failed;

    SDL_Mutex *wait_mutex;
    SDL_Condition *wait_condition;

    mano_task_pool_t *workers;

    void (*report_failure)(void *context, const char *reason,
                           size_t reason_size);

    bool (*failed)(void *context);
    void *context;
};

static void capture_line_list_destroy(mano_capture_journal_line_list_t *list) {
    for (size_t i = 0; i < list->count; ++i) {
        free(list->items[i].line);
    }

    free(list->items);
    memset(list, 0, sizeof(*list));
}

static bool capture_line_list_push(mano_capture_journal_line_list_t *list,
                                   uint64_t time_ms, const char *line,
                                   size_t size) {
    if (list->count == list->capacity) {
        size_t next = list->capacity == 0U ? 16U : list->capacity * 2U;

        mano_capture_journal_line_t *items =
            realloc(list->items, next * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        list->items = items;
        list->capacity = next;
    }

    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return false;
    }

    memcpy(copy, line, size);
    copy[size] = '\0';
    list->items[list->count].time_ms = time_ms;
    list->items[list->count].line = copy;
    list->items[list->count].line_size = size;
    ++list->count;
    return true;
}

static void capture_voice_event_destroy(mano_recording_voice_event_t *value) {
    free(value->file);
    value->file = NULL;
}

static bool
capture_voice_event_clone(mano_recording_voice_event_t *out,
                          const mano_recording_voice_event_t *value) {
    *out = *value;
    out->file = NULL;

    if (value->file != NULL) {
        mano_text_result_t copy =
            mano_recording_text_copy(value->file, strlen(value->file));

        if (copy.status != MANO_OK) {
            return false;
        }

        out->file = copy.text;
    }

    return true;
}

static void capture_result_list_destroy(mano_capture_result_list_t *list) {
    for (size_t i = 0; i < list->count; ++i) {
        capture_voice_event_destroy(&list->items[i].voice);
    }

    free(list->items);
    memset(list, 0, sizeof(*list));
}

static bool
capture_result_list_push(mano_capture_result_list_t *list,
                         const mano_capture_worker_result_t *value) {
    if (list->count == list->capacity) {
        size_t next = list->capacity == 0U ? 16U : list->capacity * 2U;

        mano_capture_worker_result_t *items =
            realloc(list->items, next * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        list->items = items;
        list->capacity = next;
    }

    list->items[list->count] = *value;

    memset(&list->items[list->count].voice, 0,
           sizeof(list->items[list->count].voice));

    if (!capture_voice_event_clone(&list->items[list->count].voice,
                                   &value->voice)) {
        return false;
    }

    ++list->count;
    return true;
}

static void capture_finalize(mano_capture_journal_t *journal);
static void capture_request_flush(mano_capture_journal_t *journal);

static void capture_report_failure(mano_capture_journal_t *journal,
                                   const char *key, size_t key_size) {
    if (journal->report_failure == NULL) {
        return;
    }

    mano_text_result_t text = mano_recording_text_localized(key, key_size);

    if (text.status == MANO_OK) {
        journal->report_failure(journal->context, text.text, strlen(text.text));
        free(text.text);
    }
}

static void capture_report_reason(mano_capture_journal_t *journal,
                                  const char *reason, size_t reason_size) {
    if (journal->report_failure == NULL) {
        return;
    }

    journal->report_failure(journal->context, reason, reason_size);
}

static void capture_character_failure(void *context, const char *reason,
                                      size_t reason_size) {
    capture_report_reason(context, reason, reason_size);
}

static uint64_t capture_next_time(mano_capture_journal_t *journal,
                                  uint64_t time) {
    if (journal->has_events && time < journal->last_event_time) {
        time = journal->last_event_time;
    }

    journal->has_events = true;
    journal->last_event_time = time;
    return time;
}

static void capture_push_result(mano_capture_journal_t *journal,
                                const mano_capture_worker_result_t *result) {
    SDL_LockMutex(journal->results_mutex);
    capture_result_list_push(&journal->results, result);
    SDL_UnlockMutex(journal->results_mutex);
}

static void capture_settle(mano_capture_journal_t *journal,
                           mano_capture_job_ticket_t *ticket) {
    if (atomic_exchange(&ticket->settled, true)) {
        return;
    }

    if (atomic_fetch_sub(&journal->outstanding, 1U) != 1U) {
        return;
    }

    if (atomic_load(&journal->finish_requested)) {
        capture_finalize(journal);
    }
}

static void capture_work_run(void *context) {
    mano_capture_work_context_t *work = context;

    if (work->work.run != NULL) {
        work->work.run(work->work.context);
    }
}

static void capture_work_discard(void *context) {
    mano_capture_work_context_t *work = context;

    if (work->work.discard != NULL) {
        work->work.discard(work->work.context);
    }

    capture_settle(work->journal, work->ticket);
    free(work->ticket);
    free(work);
}

static void capture_noop_run(void *context) { (void)context; }

bool mano_capture_journal_submit(mano_capture_journal_t *journal,
                                 mano_capture_work_t work) {
    if (journal == NULL) {
        return false;
    }

    mano_capture_work_context_t *context = calloc(1U, sizeof(*context));
    mano_capture_job_ticket_t *ticket = calloc(1U, sizeof(*ticket));

    if (context == NULL || ticket == NULL) {
        free(context);
        free(ticket);
        return false;
    }

    atomic_init(&ticket->settled, false);
    context->work = work;
    context->journal = journal;
    context->ticket = ticket;

    atomic_fetch_add(&journal->outstanding, 1U);

    mano_task_pool_job_t pool_work = {
        .run = capture_work_run,
        .context = context,
    };

    mano_task_pool_job_t pool_discard = {
        .run = capture_work_discard,
        .context = context,
    };

    if (mano_task_pool_submit(journal->workers, pool_work, pool_discard) !=
        MANO_OK) {
        atomic_fetch_sub(&journal->outstanding, 1U);
        free(ticket);
        free(context);
        return false;
    }

    return true;
}

static bool capture_submit_run(void *context, void (*run)(void *),
                               void *run_context) {
    mano_capture_journal_t *journal = context;

    mano_capture_work_t work = {
        .run = run,
        .context = run_context,
    };

    return mano_capture_journal_submit(journal, work);
}

bool mano_capture_journal_append_character(
    mano_capture_journal_t *journal,
    const mano_recording_character_definition_t *value) {
    if (journal == NULL) {
        return false;
    }

    return mano_capture_character_writer_append(journal->characters, value,
                                                capture_submit_run, journal);
}

static void capture_push_line(mano_capture_journal_t *journal,
                              const mano_recording_event_t *value) {
    char *line = NULL;
    size_t size = 0U;
    mano_text_result_t encoded = mano_recording_event_encode(value);

    if (encoded.status != MANO_OK) {
        return;
    }

    line = encoded.text;
    size = strlen(line);

    if (!capture_line_list_push(&journal->pending, value->time_ms, line,
                                size)) {
        free(line);
        return;
    }

    journal->pending_bytes += size;
    free(line);
}

void mano_capture_journal_push(mano_capture_journal_t *journal,
                               const mano_recording_event_t *value) {
    if (journal == NULL || value == NULL) {
        return;
    }

    mano_recording_event_t copy = {0};

    if (mano_recording_event_clone(&copy, value) != MANO_OK) {
        return;
    }

    copy.time_ms = capture_next_time(journal, value->time_ms);
    capture_push_line(journal, &copy);
    mano_recording_event_destroy(&copy);

    if (!journal->flush_in_flight &&
        (journal->pending.count >= MANO_CAPTURE_MAX_PENDING_EVENTS ||
         journal->pending_bytes >= MANO_CAPTURE_MAX_PENDING_BYTES)) {
        capture_request_flush(journal);
    }
}

void mano_capture_journal_push_seed(mano_capture_journal_t *journal,
                                    const mano_recording_event_t *value) {
    if (journal == NULL || value == NULL) {
        return;
    }

    mano_recording_event_t copy = {0};

    if (mano_recording_event_clone(&copy, value) != MANO_OK) {
        return;
    }

    copy.time_ms = 0U;
    capture_push_line(journal, &copy);
    mano_recording_event_destroy(&copy);
}

void mano_capture_journal_push_voice(mano_capture_journal_t *journal,
                                     const mano_encoded_voice_t *value) {
    if (journal == NULL || value == NULL) {
        return;
    }

    mano_capture_worker_result_t result = {
        .type = MANO_CAPTURE_RESULT_VOICE,
        .ok = true,
        .time_ms = value->time_ms,
        .voice = value->voice,
    };

    capture_push_result(journal, &result);
}

static void capture_collect(mano_capture_journal_t *journal,
                            mano_capture_journal_line_list_t *out,
                            uint64_t now_ticks) {
    mano_capture_result_list_t batch = {0};
    SDL_LockMutex(journal->results_mutex);
    batch = journal->results;
    memset(&journal->results, 0, sizeof(journal->results));
    SDL_UnlockMutex(journal->results_mutex);

    for (size_t i = 0U; i < batch.count; ++i) {
        mano_capture_worker_result_t *result = &batch.items[i];

        if (result->type == MANO_CAPTURE_RESULT_FLUSH) {
            journal->flush_in_flight = false;
            journal->last_flush_ticks = now_ticks;

            if (!result->ok) {
                capture_report_failure(journal, "errSaveFailed",
                                       sizeof("errSaveFailed") - 1U);
            }

            continue;
        }

        mano_recording_event_t event = {0};
        event.time_ms = capture_next_time(journal, result->time_ms);
        event.kind = MANO_EVENT_KIND_VOICE;
        event.voice = result->voice;
        capture_push_line(journal, &event);
        event.voice.file = NULL;
    }

    capture_result_list_destroy(&batch);
    (void)out;
}

static void capture_flush_worker(void *context) {
    mano_capture_flush_context_t *flush = context;
    mano_recording_text_list_t lines = {0};
    bool ok = true;

    for (size_t i = 0U; i < flush->snapshot->count; ++i) {
        if (mano_recording_text_list_push(
                &lines, flush->snapshot->items[i].line,
                flush->snapshot->items[i].line_size) != MANO_OK) {
            ok = false;
            break;
        }
    }

    if (ok) {
        ok = mano_journal_append_events(flush->journal->events_path,
                                        strlen(flush->journal->events_path),
                                        &lines);
    }

    mano_recording_text_list_destroy(&lines);

    mano_capture_worker_result_t result = {
        .type = MANO_CAPTURE_RESULT_FLUSH,
        .ok = ok,
    };

    capture_push_result(flush->journal, &result);
}

static void capture_request_flush(mano_capture_journal_t *journal) {
    if (journal->flush_in_flight || journal->pending.count == 0U) {
        return;
    }

    mano_capture_flush_context_t *flush = calloc(1U, sizeof(*flush));

    if (flush == NULL) {
        return;
    }

    flush->journal = journal;
    flush->snapshot = calloc(1U, sizeof(*flush->snapshot));

    if (flush->snapshot == NULL) {
        free(flush);
        return;
    }

    *flush->snapshot = journal->pending;
    memset(&journal->pending, 0, sizeof(journal->pending));
    journal->pending_bytes = 0U;
    journal->flush_in_flight = true;

    mano_capture_work_t work = {
        .run = capture_flush_worker,
        .discard = NULL,
        .context = flush,
    };

    if (mano_capture_journal_submit(journal, work)) {
        return;
    }

    journal->pending = *flush->snapshot;
    memset(flush->snapshot, 0, sizeof(*flush->snapshot));
    journal->pending_bytes = 0U;

    for (size_t i = 0U; i < journal->pending.count; ++i) {
        journal->pending_bytes += journal->pending.items[i].line_size;
    }

    journal->flush_in_flight = false;
    capture_line_list_destroy(flush->snapshot);
    free(flush->snapshot);
    free(flush);
}

void mano_capture_journal_update(mano_capture_journal_t *journal,
                                 uint64_t now_ticks) {
    if (journal == NULL) {
        return;
    }

    bool settle_failed = atomic_exchange(&journal->settle_failed, false);

    if (settle_failed) {
        mano_log_message(MANO_LOG_LEVEL_WARNING, "logUnexpectedErrorUnknown");
    }

    while (mano_task_pool_poll(journal->workers)) {
    }

    capture_collect(journal, &journal->pending, now_ticks);

    if (journal->flush_in_flight || journal->pending.count == 0U) {
        return;
    }

    bool due = now_ticks - journal->last_flush_ticks >=
               MANO_RECORDING_FLUSH_INTERVAL_MS;

    bool full = journal->pending.count >= MANO_CAPTURE_MAX_PENDING_EVENTS ||
                journal->pending_bytes >= MANO_CAPTURE_MAX_PENDING_BYTES;

    if (due || full) {
        capture_request_flush(journal);
    }
}

void capture_finalize(mano_capture_journal_t *journal) {
    if (atomic_exchange(&journal->finalize_started, true)) {
        return;
    }

    capture_collect(journal, &journal->final_lines, journal->last_flush_ticks);

    if (journal->final_lines.count > 0U) {
        mano_recording_text_list_t lines = {0};

        for (size_t i = 0U; i < journal->final_lines.count; ++i) {
            (void)mano_recording_text_list_push(
                &lines, journal->final_lines.items[i].line,
                journal->final_lines.items[i].line_size);
        }

        if (!mano_journal_append_events(journal->events_path,
                                        strlen(journal->events_path), &lines)) {
            capture_report_failure(journal, "errSaveFailed",
                                   sizeof("errSaveFailed") - 1U);
        }

        mano_recording_text_list_destroy(&lines);
    }

    char *error = NULL;
    mano_manifest_t saved = {0};

    if (mano_manifest_clone(&saved, &journal->meta) == MANO_OK) {
        saved.end_ms = journal->final_end_ms;

        saved.duration_ms = journal->has_events
                                ? journal->last_event_time
                                : journal->final_fallback_duration_ms;

        if (!mano_manifest_write(journal->directory, strlen(journal->directory),
                                 &saved, &error)) {
            if (error != NULL) {
                capture_report_reason(journal, error, strlen(error));
                free(error);
                error = NULL;
            } else {
                capture_report_failure(journal, "packageErrorSave",
                                       sizeof("packageErrorSave") - 1U);
            }
        }

        mano_manifest_destroy(&saved);
    }

    char *done_path = NULL;

    mano_text_result_t resolved = mano_file_join(
        journal->directory, strlen(journal->directory),
        MANO_RECORDING_DONE_NAME, sizeof(MANO_RECORDING_DONE_NAME) - 1U);

    if (resolved.status == MANO_OK) {
        done_path = resolved.text;

        if (mano_file_io_write_text(done_path, strlen(done_path), "", 0U) !=
            MANO_OK) {
            capture_report_failure(journal, "errSaveFailed",
                                   sizeof("errSaveFailed") - 1U);
        }

        free(done_path);
    } else {
        capture_report_failure(journal, "errSaveFailed",
                               sizeof("errSaveFailed") - 1U);
    }

    bool failed = journal->failed != NULL && journal->failed(journal->context);

    if (!failed) {
        mano_log_message_args(MANO_LOG_LEVEL_INFO, "logRecordingSaved",
                              journal->directory);
    }

    atomic_store(&journal->finished_flag, true);
    SDL_LockMutex(journal->wait_mutex);
    SDL_BroadcastCondition(journal->wait_condition);
    SDL_UnlockMutex(journal->wait_mutex);
}

void mano_capture_journal_finish(mano_capture_journal_t *journal,
                                 int64_t end_ms,
                                 uint64_t fallback_duration_ms) {
    if (journal == NULL || atomic_exchange(&journal->finish_started, true)) {
        return;
    }

    journal->final_end_ms = end_ms;
    journal->final_fallback_duration_ms = fallback_duration_ms;
    capture_collect(journal, &journal->final_lines, journal->last_flush_ticks);
    journal->pending = (mano_capture_journal_line_list_t){0};
    journal->pending_bytes = 0U;
    atomic_store(&journal->finish_requested, true);

    mano_capture_work_t work = {
        .run = capture_noop_run,
        .context = NULL,
    };

    if (!mano_capture_journal_submit(journal, work)) {
        capture_finalize(journal);
    }
}

bool mano_capture_journal_finished(const mano_capture_journal_t *journal) {
    if (journal == NULL) {
        return false;
    }

    return atomic_load(&journal->finished_flag);
}

bool mano_capture_journal_wait_finished(mano_capture_journal_t *journal,
                                        uint32_t timeout_ms) {
    if (journal == NULL) {
        return false;
    }

    SDL_LockMutex(journal->wait_mutex);
    uint32_t remaining = timeout_ms;

    while (!atomic_load(&journal->finished_flag) && remaining > 0U) {
        Uint32 slice = remaining > 100U ? 100 : (Sint32)remaining;
        Uint64 before = SDL_GetTicks();

        SDL_WaitConditionTimeout(journal->wait_condition, journal->wait_mutex,
                                 (Sint32)slice);

        Uint64 elapsed = SDL_GetTicks() - before;
        remaining = elapsed >= remaining ? 0U : remaining - (uint32_t)elapsed;
    }

    bool done = atomic_load(&journal->finished_flag);
    SDL_UnlockMutex(journal->wait_mutex);

    if (atomic_exchange(&journal->settle_failed, false)) {
        mano_log_message(MANO_LOG_LEVEL_WARNING, "logUnexpectedErrorUnknown");
    }

    return done;
}

mano_capture_journal_t *
mano_capture_journal_create(mano_journal_setup_t *setup) {
    if (setup == NULL || setup->directory == NULL ||
        setup->events_path == NULL || setup->worker_count < 1) {
        if (setup != NULL) {
            free(setup->directory);
            free(setup->events_path);
            mano_manifest_destroy(&setup->meta);
        }

        return NULL;
    }

    mano_capture_journal_t *journal = calloc(1U, sizeof(*journal));

    if (journal == NULL) {
        free(setup->directory);
        free(setup->events_path);
        mano_manifest_destroy(&setup->meta);
        return NULL;
    }

    journal->directory = setup->directory;
    journal->events_path = setup->events_path;
    journal->meta = setup->meta;
    journal->last_flush_ticks = setup->start_ticks;
    journal->report_failure = setup->report_failure;
    journal->failed = setup->failed;
    journal->context = setup->context;
    atomic_init(&journal->outstanding, 0U);
    atomic_init(&journal->finish_started, false);
    atomic_init(&journal->finish_requested, false);
    atomic_init(&journal->finalize_started, false);
    atomic_init(&journal->finished_flag, false);
    atomic_init(&journal->settle_failed, false);

    journal->characters = mano_capture_character_writer_create(
        setup->directory, capture_character_failure, journal);

    if (journal->characters == NULL) {
        mano_capture_journal_destroy(journal);
        return NULL;
    }

    setup->directory = NULL;

    journal->results_mutex = SDL_CreateMutex();
    journal->wait_mutex = SDL_CreateMutex();
    journal->wait_condition = SDL_CreateCondition();

    if (journal->results_mutex == NULL || journal->wait_mutex == NULL ||
        journal->wait_condition == NULL) {
        mano_capture_journal_destroy(journal);
        return NULL;
    }

    if (mano_task_pool_create(setup->worker_count, &journal->workers) !=
        MANO_OK) {
        mano_capture_journal_destroy(journal);
        return NULL;
    }

    return journal;
}

void mano_capture_journal_destroy(mano_capture_journal_t *journal) {
    if (journal == NULL) {
        return;
    }

    mano_task_pool_destroy(journal->workers);
    capture_line_list_destroy(&journal->pending);
    capture_line_list_destroy(&journal->final_lines);
    capture_result_list_destroy(&journal->results);

    if (journal->wait_condition != NULL) {
        SDL_DestroyCondition(journal->wait_condition);
    }

    if (journal->wait_mutex != NULL) {
        SDL_DestroyMutex(journal->wait_mutex);
    }

    mano_capture_character_writer_destroy(journal->characters);

    if (journal->results_mutex != NULL) {
        SDL_DestroyMutex(journal->results_mutex);
    }

    mano_manifest_destroy(&journal->meta);
    free(journal->directory);
    free(journal->events_path);
    free(journal);
}
