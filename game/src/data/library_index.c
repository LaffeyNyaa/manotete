#include "manotete/game/data/library_index.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/sha256.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/digest_memo.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/engine/platform/file_io_types.h"
#include "manotete/game/data/list.h"
#include "manotete/game/data/text.h"

#include "locales_embedded.h"

typedef struct library_hit {
    mano_sha256_digest_t digest;
    char *path;
} library_hit_t;

typedef struct library_hit_list {
    library_hit_t *items;
    size_t count;
    size_t capacity;
} library_hit_list_t;

typedef struct library_sink {
    mtx_t mutex;
    library_hit_list_t done;
    bool finished;
} library_sink_t;

typedef struct library_job {
    library_sink_t *sink;
    char *user_dir;
    library_hit_list_t files;
} library_job_t;

struct mano_library_index {
    char *user_dir;
    library_sink_t *sink;
    mano_background_task_set_t *tasks;
    library_hit_list_t by_digest;
    bool started;
    bool indexed;
};

static void hit_list_clear(library_hit_list_t *list) {
    for (size_t index = 0U; index < list->count; ++index) {
        free(list->items[index].path);
    }

    free(list->items);
    *list = (library_hit_list_t){NULL, 0U, 0U};
}

static bool append_path(library_hit_list_t *list, const char *path,
                        size_t path_size) {
    if (mano_list_reserve((void **)&list->items, &list->capacity,
                          list->count + 1U, sizeof(library_hit_t)) != MANO_OK) {
        return false;
    }

    char *copy = NULL;

    if (mano_text_copy(path, path_size, &copy) != MANO_OK) {
        return false;
    }

    list->items[list->count].digest = (mano_sha256_digest_t){{0}};
    list->items[list->count].path = copy;
    list->count += 1U;
    return true;
}

static int compare_hits(const void *left, const void *right) {
    const library_hit_t *a = left;
    const library_hit_t *b = right;
    return strcmp(a->path, b->path);
}

typedef struct walk_context {
    char *directory;
    library_hit_list_t files;
    size_t depth;
} walk_context_t;

static bool visit_walk_entry(const char *name, size_t name_size,
                             bool is_directory, void *user) {
    if (name_size == 0U || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        return true;
    }

    walk_context_t *context = user;

    const mano_text_result_t path = mano_file_join(
        context->directory, strlen(context->directory), name, name_size);

    if (path.status != MANO_OK) {
        return true;
    }

    if (is_directory) {
        if (context->depth < 16U) {
            walk_context_t child = {
                path.text, {NULL, 0U, 0U}, context->depth + 1U};

            (void)mano_file_io_entries(path.text, strlen(path.text), "", 0U,
                                       MANO_FILE_ENTRY_FILTER_ALL,
                                       visit_walk_entry, &child);

            if (mano_list_reserve((void **)&context->files.items,
                                  &context->files.capacity,
                                  context->files.count + child.files.count,
                                  sizeof(library_hit_t)) == MANO_OK) {
                for (size_t index = 0U; index < child.files.count; ++index) {
                    context->files.items[context->files.count] =
                        child.files.items[index];

                    context->files.count += 1U;
                }

                free(child.files.items);
            } else {
                hit_list_clear(&child.files);
            }
        }
    } else {
        (void)append_path(&context->files, path.text, strlen(path.text));
    }

    free(path.text);
    return true;
}

static void hash_job(void *context) {
    library_job_t *job = context;
    library_sink_t *sink = job->sink;
    const char *user_dir = job->user_dir;
    const size_t user_dir_size = strlen(user_dir);
    mano_digest_memo_t *memo = NULL;

    const mano_text_result_t cache =
        mano_file_join(user_dir, user_dir_size, "cache", sizeof("cache") - 1U);

    const mano_text_result_t memos =
        cache.status == MANO_OK
            ? mano_file_join(cache.text, strlen(cache.text), "library_digests",
                             sizeof("library_digests") - 1U)
            : (mano_text_result_t){MANO_ERR_ALLOC, NULL};

    free(cache.text);

    if (memos.status == MANO_OK) {
        (void)mano_digest_memo_create(memos.text, strlen(memos.text), &memo);
        free(memos.text);
    }

    for (size_t index = 0U; index < job->files.count; ++index) {
        const char *path = job->files.items[index].path;
        mano_sha256_digest_t digest = {{0}};

        const bool hashed =
            (memo != NULL && mano_digest_memo_digest(memo, path, strlen(path),
                                                     &digest) == MANO_OK) ||
            mano_sha256_hash_file(path, &digest) == MANO_OK;

        if (!hashed) {
            // A file that will not hash stays out of the index so the next
            // launch tries it again; the warning carries the path.
            mano_log_message_args(MANO_LOG_LEVEL_WARNING,
                                  mano_i18n_embedded_key_logUnexpectedError,
                                  path);

            continue;
        }

        mtx_lock(&sink->mutex);
        const bool appended = append_path(&sink->done, path, strlen(path));

        if (appended) {
            sink->done.items[sink->done.count - 1U].digest = digest;
        }

        mtx_unlock(&sink->mutex);

        if (!appended) {
            break;
        }
    }

    mano_digest_memo_destroy(memo);
    mtx_lock(&sink->mutex);
    sink->finished = true;
    mtx_unlock(&sink->mutex);
    hit_list_clear(&job->files);
    free(job->user_dir);
    free(job);
}

mano_status_t mano_library_index_create(const char *user_dir,
                                        size_t user_dir_size,
                                        mano_library_index_t **out) {
    if (user_dir == NULL || user_dir_size == 0U || out == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_library_index_t *index = calloc(1U, sizeof(*index));

    if (index == NULL) {
        return MANO_ERR_ALLOC;
    }

    index->sink = calloc(1U, sizeof(library_sink_t));

    if (index->sink == NULL ||
        mtx_init(&index->sink->mutex, mtx_plain) != thrd_success) {
        free(index->sink);
        free(index);
        return MANO_ERR_ALLOC;
    }

    const mano_status_t status =
        mano_text_copy(user_dir, user_dir_size, &index->user_dir);

    if (status != MANO_OK) {
        mtx_destroy(&index->sink->mutex);
        free(index->sink);
        free(index);
        return status;
    }

    *out = index;
    return MANO_OK;
}

void mano_library_index_destroy(mano_library_index_t *index) {
    if (index == NULL) {
        return;
    }

    mano_background_task_set_destroy(index->tasks);
    mtx_destroy(&index->sink->mutex);
    hit_list_clear(&index->sink->done);
    free(index->sink);
    hit_list_clear(&index->by_digest);
    free(index->user_dir);
    free(index);
}

void mano_library_index_start(mano_library_index_t *index) {
    if (index == NULL || index->started) {
        return;
    }

    index->started = true;

    if (mano_background_task_set_create(&index->tasks) != MANO_OK) {
        index->indexed = true;
        return;
    }

    const char *categories[] = {"maps", "characters"};
    library_hit_list_t files = {NULL, 0U, 0U};

    for (size_t category = 0U; category < 2U; ++category) {
        const size_t size = strlen(categories[category]);

        const mano_text_result_t path =
            mano_file_join(index->user_dir, strlen(index->user_dir),
                           categories[category], size);

        if (path.status == MANO_OK) {
            walk_context_t context = {path.text, {NULL, 0U, 0U}, 0U};

            (void)mano_file_io_entries(path.text, strlen(path.text), "", 0U,
                                       MANO_FILE_ENTRY_FILTER_ALL,
                                       visit_walk_entry, &context);

            free(path.text);

            if (mano_list_reserve((void **)&files.items, &files.capacity,
                                  files.count + context.files.count,
                                  sizeof(library_hit_t)) == MANO_OK) {
                for (size_t index_file = 0U; index_file < context.files.count;
                     ++index_file) {
                    files.items[files.count] = context.files.items[index_file];
                    files.count += 1U;
                }

                free(context.files.items);
            } else {
                hit_list_clear(&context.files);
                break;
            }
        }
    }

    if (files.count > 1U) {
        qsort(files.items, files.count, sizeof(library_hit_t), compare_hits);
    }

    library_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        hit_list_clear(&files);
        index->indexed = true;
        return;
    }

    job->sink = index->sink;
    job->user_dir = NULL;
    job->files = files;

    const mano_status_t copied = mano_text_copy(
        index->user_dir, strlen(index->user_dir), &job->user_dir);

    if (copied != MANO_OK) {
        hit_list_clear(&files);
        free(job);
        index->indexed = true;
        return;
    }

    const mano_background_task_t task = {hash_job, job};

    if (mano_background_task_set_start(index->tasks, task) != MANO_OK) {
        hit_list_clear(&job->files);
        free(job->user_dir);
        free(job);
        index->indexed = true;
    }
}

void mano_library_index_pump(mano_library_index_t *index) {
    if (index == NULL) {
        return;
    }

    library_hit_list_t done = {NULL, 0U, 0U};
    bool finished = false;

    mtx_lock(&index->sink->mutex);
    done = index->sink->done;
    index->sink->done = (library_hit_list_t){NULL, 0U, 0U};
    finished = index->sink->finished;
    mtx_unlock(&index->sink->mutex);

    for (size_t index_hit = 0U; index_hit < done.count; ++index_hit) {
        bool present = false;

        for (size_t existing = 0U; existing < index->by_digest.count;
             ++existing) {
            if (memcmp(index->by_digest.items[existing].digest.bytes,
                       done.items[index_hit].digest.bytes, 32U) == 0) {
                present = true;
                break;
            }
        }

        if (present) {
            free(done.items[index_hit].path);
            continue;
        }

        if (mano_list_reserve((void **)&index->by_digest.items,
                              &index->by_digest.capacity,
                              index->by_digest.count + 1U,
                              sizeof(library_hit_t)) != MANO_OK) {
            free(done.items[index_hit].path);
            continue;
        }

        index->by_digest.items[index->by_digest.count] = done.items[index_hit];
        index->by_digest.count += 1U;
    }

    free(done.items);

    if (finished) {
        index->indexed = true;
    }

    if (index->tasks != NULL) {
        mano_background_task_set_reap(index->tasks);
    }
}

bool mano_library_index_ready(const mano_library_index_t *index) {
    return index != NULL && index->indexed;
}

mano_text_result_t mano_library_index_find(const mano_library_index_t *index,
                                           mano_sha256_digest_t digest) {
    if (index == NULL) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    for (size_t entry = 0U; entry < index->by_digest.count; ++entry) {
        if (memcmp(index->by_digest.items[entry].digest.bytes, digest.bytes,
                   32U) == 0) {
            char *found = NULL;
            const char *path = index->by_digest.items[entry].path;

            const mano_status_t status =
                mano_text_copy(path, strlen(path), &found);

            return (mano_text_result_t){status, found};
        }
    }

    char *empty = NULL;
    const mano_status_t status = mano_text_copy("", 0U, &empty);
    return (mano_text_result_t){status, empty};
}
