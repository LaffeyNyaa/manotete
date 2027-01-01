#include "manotete/game/recording/recorder_ops.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/file_io.h"
#include "manotete/game/recording/manifest.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/recording_recovery.h"
#include "manotete/game/recording/recording_text.h"

static bool path_visitor(const char *name, size_t name_size, bool is_directory,
                         void *user) {
    mano_recording_text_list_t *names = (mano_recording_text_list_t *)user;

    if (is_directory) {
        return true;
    }

    return mano_recording_text_list_push(names, name, name_size) == MANO_OK;
}

void mano_recorder_ops_recover_recordings(const char *root, size_t root_size) {
    mano_recording_text_list_t names = {0};

    if (mano_file_io_entries(root, root_size, "", 0U,
                             MANO_FILE_ENTRY_FILTER_DIRECTORIES, path_visitor,
                             &names) != MANO_OK) {
        return;
    }

    for (size_t index = 0; index < names.count; ++index) {
        const char *name = names.items[index];

        if (mano_hidden_entry(name, strlen(name))) {
            continue;
        }

        mano_text_result_t directory =
            mano_file_join(root, root_size, name, strlen(name));

        if (directory.status != MANO_OK) {
            continue;
        }

        bool locked =
            mano_recording_locked(directory.text, strlen(directory.text));

        mano_text_result_t events = mano_file_join(
            directory.text, strlen(directory.text), MANO_RECORDING_EVENTS_NAME,
            sizeof(MANO_RECORDING_EVENTS_NAME) - 1U);

        bool has_events = false;

        if (events.status == MANO_OK) {
            mano_file_io_exists(events.text, strlen(events.text), &has_events);
            free(events.text);
        }

        if (locked || !has_events) {
            free(directory.text);
            continue;
        }

        mano_manifest_t meta;
        mano_manifest_init(&meta);
        char *error = NULL;

        bool manifest_ok = mano_manifest_read(
            directory.text, strlen(directory.text), &meta, &error);

        free(error);

        int version = 0;

        bool incompatible =
            !manifest_ok &&
            mano_manifest_format_version(directory.text, strlen(directory.text),
                                         &version) == MANO_OK &&
            !mano_format_version_supported(version);

        bool done = false;

        mano_text_result_t done_path = mano_file_join(
            directory.text, strlen(directory.text), MANO_RECORDING_DONE_NAME,
            sizeof(MANO_RECORDING_DONE_NAME) - 1U);

        if (done_path.status == MANO_OK) {
            mano_file_io_exists(done_path.text, strlen(done_path.text), &done);
            free(done_path.text);
        }

        if (incompatible || (manifest_ok && done)) {
            mano_manifest_destroy(&meta);
            free(directory.text);
            continue;
        }

        mano_manifest_t repaired;
        mano_manifest_init(&repaired);
        char *recover_error = NULL;

        bool ok = mano_recording_recovery_finalize(
            directory.text, strlen(directory.text), name, strlen(name),
            manifest_ok ? &meta : NULL, &repaired, &recover_error);

        if (ok) {
            mano_log_message_args(MANO_LOG_LEVEL_INFO, "logRecordingRecovered",
                                  name);
        } else {
            mano_log_message_args(MANO_LOG_LEVEL_WARNING, "logRecordingFailed",
                                  recover_error == NULL ? "" : recover_error);
        }

        free(recover_error);
        mano_manifest_destroy(&repaired);
        mano_manifest_destroy(&meta);
        free(directory.text);
    }

    mano_recording_text_list_destroy(&names);
}
