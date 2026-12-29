#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/library_worker.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_recovery.h"
#include "manotete/game/recording/recording_text.h"

#define MANO_SHORT_RECORDING_MS 180000ULL

typedef struct info_visitor_context {
    const char *root;
    size_t root_size;
    mano_recording_info_list_t *out;
} info_visitor_context_t;

void mano_recording_info_destroy(mano_recording_info_t *info) {
    if (info == NULL) {
        return;
    }

    free(info->directory);
    free(info->name);
    free(info->error);
    mano_manifest_destroy(&info->meta);
    memset(info, 0, sizeof(*info));
    info->playable = true;
}

void mano_recording_info_list_destroy(mano_recording_info_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0; index < list->count; ++index) {
        mano_recording_info_destroy(&list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

mano_status_t
mano_recording_info_list_clone(mano_recording_info_list_t *list,
                               const mano_recording_info_list_t *source) {
    if (list == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_recording_info_list_t result = {0};

    for (size_t index = 0; index < source->count; ++index) {
        const mano_recording_info_t *item = &source->items[index];

        if (result.count == result.capacity) {
            size_t next = result.capacity == 0U ? 8U : result.capacity * 2U;

            mano_recording_info_t *items =
                realloc(result.items, next * sizeof(*items));

            if (items == NULL) {
                mano_recording_info_list_destroy(&result);
                return MANO_ERR_ALLOC;
            }

            result.items = items;
            result.capacity = next;
        }

        mano_recording_info_t *slot = &result.items[result.count];
        memset(slot, 0, sizeof(*slot));
        slot->playable = true;

        const char *texts[3] = {item->directory, item->name, item->error};
        char **targets[3] = {&slot->directory, &slot->name, &slot->error};

        for (size_t field = 0; field < 3U; ++field) {
            if (texts[field] != NULL) {
                mano_text_result_t copy = mano_recording_text_copy(
                    texts[field], strlen(texts[field]));

                if (copy.status != MANO_OK) {
                    mano_recording_info_destroy(slot);
                    mano_recording_info_list_destroy(&result);
                    return copy.status;
                }

                *targets[field] = copy.text;
            }
        }

        if (mano_manifest_clone(&slot->meta, &item->meta) != MANO_OK) {
            mano_recording_info_destroy(slot);
            mano_recording_info_list_destroy(&result);
            return MANO_ERR_ALLOC;
        }

        slot->playable = item->playable;
        ++result.count;
    }

    mano_recording_info_list_destroy(list);
    *list = result;
    return MANO_OK;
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

static bool directory_visitor(const char *name, size_t name_size,
                              bool is_directory, void *user) {
    info_visitor_context_t *context = (info_visitor_context_t *)user;

    if (!is_directory || mano_hidden_entry(name, name_size)) {
        return true;
    }

    mano_text_result_t directory =
        mano_file_join(context->root, context->root_size, name, name_size);

    if (directory.status != MANO_OK) {
        return true;
    }

    mano_manifest_t meta;
    mano_manifest_init(&meta);
    char *error = NULL;

    bool manifest_ok = mano_manifest_read(
        directory.text, strlen(directory.text), &meta, &error);

    free(error);

    bool has_events = false;

    if (!manifest_ok) {
        mano_text_result_t events = mano_file_join(
            directory.text, strlen(directory.text), MANO_RECORDING_EVENTS_NAME,
            sizeof(MANO_RECORDING_EVENTS_NAME) - 1U);

        if (events.status == MANO_OK) {
            mano_file_io_exists(events.text, strlen(events.text), &has_events);
            free(events.text);
        }
    }

    if (!manifest_ok && !has_events) {
        mano_manifest_destroy(&meta);
        free(directory.text);
        return true;
    }

    bool done = false;

    mano_text_result_t done_path = mano_file_join(
        directory.text, strlen(directory.text), MANO_RECORDING_DONE_NAME,
        sizeof(MANO_RECORDING_DONE_NAME) - 1U);

    if (done_path.status == MANO_OK) {
        mano_file_io_exists(done_path.text, strlen(done_path.text), &done);
        free(done_path.text);
    }

    bool locked = mano_recording_locked(directory.text, strlen(directory.text));
    mano_recording_info_t entry = {0};
    entry.playable = true;
    entry.directory = directory.text;
    entry.name = malloc(name_size + 1U);

    if (entry.name != NULL) {
        memcpy(entry.name, name, name_size);
        entry.name[name_size] = '\0';
    }

    if (manifest_ok) {
        entry.meta = meta;
        memset(&meta, 0, sizeof(meta));
    }

    int version = 0;

    if (!manifest_ok &&
        mano_manifest_format_version(directory.text, strlen(directory.text),
                                     &version) &&
        !mano_format_version_supported(version)) {
        entry.meta.name = malloc(name_size + 1U);

        if (entry.meta.name != NULL) {
            memcpy(entry.meta.name, name, name_size);
            entry.meta.name[name_size] = '\0';
        }

        entry.playable = false;
        entry.error = malloc(1U);

        if (entry.error != NULL) {
            entry.error[0] = '\0';
        }

        mano_text_result_t message = mano_recording_text_localized(
            "recordingErrorVersion", sizeof("recordingErrorVersion") - 1U);

        if (message.status == MANO_OK) {
            free(entry.error);
            entry.error = message.text;
        }
    } else if (!locked && (!manifest_ok || !done)) {
        mano_manifest_t repaired;
        mano_manifest_init(&repaired);
        char *recover_error = NULL;

        if (mano_recording_recovery_finalize(
                directory.text, strlen(directory.text), name, name_size,
                manifest_ok ? &meta : NULL, &repaired, &recover_error)) {
            mano_manifest_destroy(&entry.meta);
            entry.meta = repaired;

            mano_log_message_args(MANO_LOG_LEVEL_INFO, "logRecordingRecovered",
                                  name);
        } else {
            entry.playable = false;
            entry.error = malloc(1U);

            if (entry.error != NULL) {
                entry.error[0] = '\0';
            }

            mano_text_result_t message = mano_recording_text_localized(
                "recordingErrorCorrupt", sizeof("recordingErrorCorrupt") - 1U);

            if (message.status == MANO_OK) {
                free(entry.error);
                entry.error = message.text;
            }

            mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logRecordingFailed",
                                  recover_error == NULL ? "" : recover_error);
        }

        free(recover_error);
        mano_manifest_destroy(&repaired);
    }

    bool ok = entry.name != NULL && push_info(context->out, &entry);

    if (!ok) {
        mano_recording_info_destroy(&entry);
    }

    mano_manifest_destroy(&meta);
    return ok;
}

static int compare_info_descending(const void *left, const void *right) {
    const mano_recording_info_t *a = (const mano_recording_info_t *)left;
    const mano_recording_info_t *b = (const mano_recording_info_t *)right;

    if (a->meta.start_ms != b->meta.start_ms) {
        return a->meta.start_ms > b->meta.start_ms ? -1 : 1;
    }

    return strcmp(a->name == NULL ? "" : a->name,
                  b->name == NULL ? "" : b->name);
}

mano_recording_info_list_t mano_library_ops_scan_root(const char *root,
                                                      size_t root_size) {
    mano_recording_info_list_t entries = {0};
    info_visitor_context_t context = {root, root_size, &entries};

    mano_file_io_entries(root, root_size, "", 0U,
                         MANO_FILE_ENTRY_FILTER_DIRECTORIES, directory_visitor,
                         &context);

    if (entries.count > 1U) {
        qsort(entries.items, entries.count, sizeof(*entries.items),
              compare_info_descending);
    }

    return entries;
}
