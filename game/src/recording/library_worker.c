#include "manotete/game/recording/library_worker.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/package.h"
#include "manotete/game/recording/recording_mutation.h"
#include "manotete/game/recording/recording_text.h"

void mano_mutation_job_init(mano_mutation_job_t *job) {
    memset(job, 0, sizeof(*job));
    atomic_init(&job->finished, false);
    job->type = MANO_OPERATION_KIND_RENAME;
}

void mano_mutation_job_destroy(mano_mutation_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->root);
    free(job->directory);
    free(job->name);
    free(job->target);
    free(job->error);
    mano_recording_text_list_destroy(&job->protected_directories);
    mano_recording_info_list_destroy(&job->entries);
    memset(job, 0, sizeof(*job));
}

mano_text_result_t mano_library_fallback_message(mano_operation_kind_t type) {
    const char *key = "errFileOperation";

    switch (type) {
    case MANO_OPERATION_KIND_IMPORT:
        key = "packageErrorImport";
        break;
    case MANO_OPERATION_KIND_EXPORT:
    case MANO_OPERATION_KIND_RENAME:
        key = "packageErrorSave";
        break;
    default:
        break;
    }

    return mano_recording_text_localized(key, strlen(key));
}

void mano_library_ops_run_mutation(const char *root, size_t root_size,
                                   mano_mutation_job_t *job) {
    if (job == NULL) {
        return;
    }

    char *error = NULL;

    switch (job->type) {
    case MANO_OPERATION_KIND_RENAME:
        job->ok = mano_recording_mutation_rename(root, root_size, job);
        break;
    case MANO_OPERATION_KIND_REMOVE:
        job->ok = mano_recording_mutation_discard(
            root, root_size, job->directory,
            job->directory == NULL ? 0U : strlen(job->directory));

        if (!job->ok) {
            mano_recording_mutation_fail_key(job, "errFileOperation",
                                             sizeof("errFileOperation") - 1U);
        }

        break;
    case MANO_OPERATION_KIND_IMPORT:
        job->ok = mano_recording_mutation_import(root, root_size, job);
        break;
    case MANO_OPERATION_KIND_EXPORT:
        job->ok = mano_package_export_archive(
            job->directory,
            job->directory == NULL ? 0U : strlen(job->directory), job->target,
            job->target == NULL ? 0U : strlen(job->target), &error);

        if (!job->ok) {
            mano_recording_mutation_fail_job(
                job, error, error == NULL ? 0U : strlen(error),
                "packageErrorSave", sizeof("packageErrorSave") - 1U);
        }

        break;
    case MANO_OPERATION_KIND_PRUNE_SHORT:
        mano_prune_short_recordings(root, root_size,
                                    &job->protected_directories);

        job->ok = true;
        break;
    case MANO_OPERATION_KIND_SCAN:
        job->ok = true;
        break;
    }

    free(error);

    if (!job->ok && job->type != MANO_OPERATION_KIND_PRUNE_SHORT) {
        const char *log_key = job->type == MANO_OPERATION_KIND_IMPORT ||
                                      job->type == MANO_OPERATION_KIND_EXPORT
                                  ? "logRecordingPackageFailed"
                                  : "logRecordingFailed";

        mano_log_message_args(MANO_LOG_LEVEL_WARNING, log_key,
                              job->target == NULL ? "" : job->target,
                              job->error == NULL ? "" : job->error);
    }

    job->entries = mano_library_ops_scan_root(root, root_size);
    job->refreshed = true;
}
