#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/library_worker.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_text.h"

#define MANO_SHORT_RECORDING_MS 180000ULL

extern mano_status_t
mano_recording_info_list_clone(mano_recording_info_list_t *list,
                               const mano_recording_info_list_t *source);

static bool path_visitor(const char *name, size_t name_size, bool is_directory,
                         void *user) {
    mano_recording_text_list_t *names = (mano_recording_text_list_t *)user;

    if (is_directory) {
        return true;
    }

    return mano_recording_text_list_push(names, name, name_size) == MANO_OK;
}

static bool push_info(mano_recording_info_list_t *list,
                      const mano_recording_info_t *value) {
    if (list->count == list->capacity) {
        size_t next = list->capacity == 0U ? 8U : list->capacity * 2U;

        mano_recording_info_t *items =
            realloc(list->items, next * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        list->items = items;
        list->capacity = next;
    }

    list->items[list->count++] = *value;
    return true;
}

typedef struct size_context {
    const char *directory;
    size_t directory_size;
    uint64_t total;
} size_context_t;

static bool size_visitor(const char *name, size_t name_size, bool is_directory,
                         void *user) {
    size_context_t *context = (size_context_t *)user;
    uint64_t size = 0U;

    if (is_directory) {
        return true;
    }

    mano_text_result_t path = mano_file_join(
        context->directory, context->directory_size, name, name_size);

    if (path.status == MANO_OK &&
        mano_file_io_size(path.text, strlen(path.text), &size) == MANO_OK) {
        context->total += size;
    }

    free(path.text);
    return true;
}

static uint64_t directory_size(const char *directory, size_t directory_size) {
    size_context_t context = {directory, directory_size, 0U};

    mano_file_io_entries(directory, directory_size, "", 0U,
                         MANO_FILE_ENTRY_FILTER_FILES, size_visitor, &context);

    return context.total;
}

static bool
protected_contains(const mano_recording_text_list_t *protected_directories,
                   const char *directory) {
    if (protected_directories == NULL) {
        return false;
    }

    for (size_t index = 0; index < protected_directories->count; ++index) {
        if (strcmp(protected_directories->items[index], directory) == 0) {
            return true;
        }
    }

    return false;
}

static bool
short_recordings(const char *root, size_t root_size,
                 const mano_recording_text_list_t *protected_directories,
                 mano_recording_info_list_t *out) {
    mano_recording_text_list_t names = {0};

    bool ok = mano_file_io_entries(root, root_size, "", 0U,
                                   MANO_FILE_ENTRY_FILTER_DIRECTORIES,
                                   path_visitor, &names) == MANO_OK;

    for (size_t index = 0; ok && index < names.count; ++index) {
        const char *name = names.items[index];

        if (mano_hidden_entry(name, strlen(name))) {
            continue;
        }

        mano_text_result_t directory =
            mano_file_join(root, root_size, name, strlen(name));

        if (directory.status != MANO_OK) {
            continue;
        }

        bool done = false;

        mano_text_result_t done_path = mano_file_join(
            directory.text, strlen(directory.text), MANO_RECORDING_DONE_NAME,
            sizeof(MANO_RECORDING_DONE_NAME) - 1U);

        if (done_path.status == MANO_OK) {
            mano_file_io_exists(done_path.text, strlen(done_path.text), &done);
            free(done_path.text);
        }

        if (!done ||
            mano_recording_locked(directory.text, strlen(directory.text)) ||
            protected_contains(protected_directories, directory.text)) {
            free(directory.text);
            continue;
        }

        mano_manifest_t meta;
        mano_manifest_init(&meta);
        char *error = NULL;

        bool read_ok = mano_manifest_read(
            directory.text, strlen(directory.text), &meta, &error);

        free(error);

        if (read_ok && meta.duration_ms < MANO_SHORT_RECORDING_MS) {
            mano_recording_info_t victim = {0};
            victim.directory = directory.text;
            victim.playable = true;
            victim.name = malloc(strlen(name) + 1U);

            if (victim.name != NULL) {
                memcpy(victim.name, name, strlen(name) + 1U);
            }

            victim.meta = meta;
            memset(&meta, 0, sizeof(meta));

            if (victim.name != NULL && push_info(out, &victim)) {
                directory.text = NULL;
            } else {
                mano_recording_info_destroy(&victim);
            }
        }

        mano_manifest_destroy(&meta);
        free(directory.text);
    }

    mano_recording_text_list_destroy(&names);
    return ok;
}

void mano_prune_short_recordings(
    const char *root, size_t root_size,
    const mano_recording_text_list_t *protected_directories) {
    mano_recording_info_list_t victims = {0};

    if (!short_recordings(root, root_size, protected_directories, &victims)) {
        mano_recording_info_list_destroy(&victims);
        return;
    }

    for (size_t index = 0; index < victims.count; ++index) {
        const mano_recording_info_t *victim = &victims.items[index];

        bool ok = mano_trash_recording((mano_trash_request_t){
            root, root_size, victim->directory, strlen(victim->directory)});

        if (ok) {
            mano_log_message_args(MANO_LOG_LEVEL_WARNING,
                                  "logRecordingPrunedShort", victim->name);
        }
    }

    mano_recording_info_list_destroy(&victims);
    mano_sweep_trash(root, root_size);
}

typedef struct prune_candidate {
    mano_recording_info_t info;
    uint64_t size;
} prune_candidate_t;

static int compare_candidate_ascending(const void *left, const void *right) {
    const prune_candidate_t *a = (const prune_candidate_t *)left;
    const prune_candidate_t *b = (const prune_candidate_t *)right;

    if (a->info.meta.start_ms != b->info.meta.start_ms) {
        return a->info.meta.start_ms < b->info.meta.start_ms ? -1 : 1;
    }

    return strcmp(a->info.name == NULL ? "" : a->info.name,
                  b->info.name == NULL ? "" : b->info.name);
}

void mano_prune_recordings(const char *root, size_t root_size,
                           const char *keep_directory,
                           size_t keep_directory_size) {
    mano_recording_info_list_t entries =
        mano_library_ops_scan_root(root, root_size);

    prune_candidate_t *candidates =
        calloc(entries.count == 0U ? 1U : entries.count, sizeof(*candidates));

    if (candidates == NULL) {
        mano_recording_info_list_destroy(&entries);
        return;
    }

    size_t candidate_count = 0U;
    uint64_t total = 0U;

    for (size_t index = 0; index < entries.count; ++index) {
        const mano_recording_info_t *entry = &entries.items[index];

        if (mano_recording_being_written(entry->directory,
                                         strlen(entry->directory))) {
            continue;
        }

        prune_candidate_t *candidate = &candidates[candidate_count];

        candidate->size =
            directory_size(entry->directory, strlen(entry->directory));

        memset(&candidate->info, 0, sizeof(candidate->info));
        candidate->info.playable = true;

        const char *texts[3] = {entry->directory, entry->name, entry->error};

        char **targets[3] = {&candidate->info.directory, &candidate->info.name,
                             &candidate->info.error};

        for (size_t field = 0; field < 3U; ++field) {
            if (texts[field] != NULL) {
                mano_text_result_t copy = mano_recording_text_copy(
                    texts[field], strlen(texts[field]));

                if (copy.status == MANO_OK) {
                    *targets[field] = copy.text;
                }
            }
        }

        if (mano_manifest_clone(&candidate->info.meta, &entry->meta) ==
            MANO_OK) {
            candidate->info.playable = entry->playable;
            total += candidate->size;
            ++candidate_count;
        } else {
            mano_recording_info_destroy(&candidate->info);
        }
    }

    if (candidate_count > 1U) {
        qsort(candidates, candidate_count, sizeof(*candidates),
              compare_candidate_ascending);
    }

    size_t remaining = candidate_count;

    for (size_t index = 0; index < candidate_count; ++index) {
        prune_candidate_t *candidate = &candidates[index];

        bool over_limit = remaining > MANO_RECORDING_MAX_RECORDINGS ||
                          total > MANO_RECORDING_MAX_TOTAL_BYTES;

        bool keep = keep_directory != NULL && keep_directory_size != 0U &&
                    candidate->info.directory != NULL &&
                    strlen(candidate->info.directory) == keep_directory_size &&
                    memcmp(candidate->info.directory, keep_directory,
                           keep_directory_size) == 0;

        if (!over_limit || keep) {
            continue;
        }

        --remaining;

        bool ok = mano_trash_recording(
            (mano_trash_request_t){root, root_size, candidate->info.directory,
                                   strlen(candidate->info.directory)});

        if (ok) {
            mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logRecordingPruned",
                                  candidate->info.name);

            total -= candidate->size;
        }
    }

    for (size_t index = 0; index < candidate_count; ++index) {
        mano_recording_info_destroy(&candidates[index].info);
    }

    free(candidates);
    mano_recording_info_list_destroy(&entries);
    mano_sweep_trash(root, root_size);
}
