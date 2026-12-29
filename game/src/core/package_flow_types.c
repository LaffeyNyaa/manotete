#include "manotete/game/core/package_flow_types.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

void mano_package_import_job_init(mano_package_import_job_t *job) {
    if (job != NULL) {
        memset(job, 0, sizeof(*job));
        job->stage = MANO_PACKAGE_STAGE_PROBE;
        job->kind = MANO_DIALOG_KIND_NONE;
        job->probe_is_map = true;
        atomic_init(&job->finished, false);
    }
}

void mano_package_import_job_destroy(mano_package_import_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->path);
    free(job->id);
    free(job->name);
    free(job->probe_error);
    free(job->import_error);
    free(job->imported_id);
    free(job);
}

void mano_package_export_job_init(mano_package_export_job_t *job) {
    if (job != NULL) {
        memset(job, 0, sizeof(*job));
        job->kind = MANO_DIALOG_KIND_NONE;
        atomic_init(&job->finished, false);
    }
}

void mano_package_export_job_destroy(mano_package_export_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->path);
    free(job->error);
    free(job);
}

void mano_script_package_job_init(mano_script_package_job_t *job) {
    if (job != NULL) {
        memset(job, 0, sizeof(*job));
        job->importing = true;
        atomic_init(&job->finished, false);
    }
}

void mano_script_package_job_destroy(mano_script_package_job_t *job) {
    if (job == NULL) {
        return;
    }

    free(job->error);
    free(job->imported_id);
    free(job->path);
    free(job->document_json);
    free(job);
}
