#include "manotete/game/core/package_flow.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/settings.h"

typedef struct package_worker_context {
    const mano_game_hooks_t *hooks;
    void *job;
    void *snapshot;
} package_worker_context_t;

struct mano_package_flow {
    const mano_game_hooks_t *hooks;
    mano_task_pool_t *tasks;
    mano_package_import_job_t *import_job;
    mano_package_export_job_t *export_job;
    mano_script_package_job_t *script_job;
    size_t revision;
    mano_package_modal_t active_modal;
    char *message;
    char *overwrite_text;
    bool busy;
    bool export_busy;
};

static void copy_owned(char **slot, const char *text) {
    (void)mano_settings_set_text(slot, text, text != NULL ? strlen(text) : 0U);
}

static void set_message(mano_package_flow_t *flow, const char *key) {
    const char *text = mano_locale_tr(mano_locale_instance(), key, strlen(key));

    if (text != NULL) {
        copy_owned(&flow->message, text);
    }
}

static void submit_probe(mano_package_flow_t *flow);
static void submit_import(mano_package_flow_t *flow);

static void probe_work(void *context) {
    package_worker_context_t *worker = context;
    mano_package_import_job_t *job = worker->job;
    const mano_game_hooks_t *hooks = worker->hooks;
    char *id = NULL;
    char *name = NULL;
    char *error = NULL;
    bool is_map = true;

    if (hooks->package_probe != NULL) {
        job->probe_ok =
            hooks->package_probe(hooks->user, job->path, strlen(job->path), &id,
                                 &name, &is_map, &error) == MANO_OK;
    } else {
        job->probe_ok = false;
    }

    (void)mano_settings_set_text(&job->id, id, id != NULL ? strlen(id) : 0U);

    (void)mano_settings_set_text(&job->name, name,
                                 name != NULL ? strlen(name) : 0U);

    (void)mano_settings_set_text(&job->probe_error, error,
                                 error != NULL ? strlen(error) : 0U);

    job->probe_is_map = is_map;
    free(id);
    free(name);
    free(error);
    atomic_store(&job->finished, true);
}

static void import_work(void *context) {
    package_worker_context_t *worker = context;
    mano_package_import_job_t *job = worker->job;
    const mano_game_hooks_t *hooks = worker->hooks;
    char *imported_id = NULL;
    char *error = NULL;

    if (hooks->package_import != NULL) {
        job->import_ok =
            hooks->package_import(hooks->user, job->path, strlen(job->path),
                                  job->probe_is_map, job->overwrite_approved,
                                  &imported_id, &error) == MANO_OK;
    } else {
        job->import_ok = false;
    }

    (void)mano_settings_set_text(&job->imported_id, imported_id,
                                 imported_id != NULL ? strlen(imported_id)
                                                     : 0U);

    (void)mano_settings_set_text(&job->import_error, error,
                                 error != NULL ? strlen(error) : 0U);

    free(imported_id);
    free(error);
    atomic_store(&job->finished, true);
}

static void export_work(void *context) {
    package_worker_context_t *worker = context;
    mano_package_export_job_t *job = worker->job;
    const mano_game_hooks_t *hooks = worker->hooks;
    char *error = NULL;

    if (hooks->package_export != NULL && worker->snapshot != NULL) {
        job->ok =
            hooks->package_export(
                hooks->user, worker->snapshot, job->path, strlen(job->path),
                job->kind == MANO_DIALOG_KIND_MAP_EXPORT, &error) == MANO_OK;
    } else {
        job->ok = false;
    }

    if (hooks->release_package_export != NULL) {
        hooks->release_package_export(hooks->user, worker->snapshot);
    }

    (void)mano_settings_set_text(&job->error, error,
                                 error != NULL ? strlen(error) : 0U);

    free(error);
    atomic_store(&job->finished, true);
}

static void script_import_work(void *context) {
    package_worker_context_t *worker = context;
    mano_script_package_job_t *job = worker->job;
    const mano_game_hooks_t *hooks = worker->hooks;
    char *document = NULL;
    char *imported_id = NULL;
    char *error = NULL;

    if (hooks->stage_script_import != NULL) {
        job->ok = hooks->stage_script_import(hooks->user, job->path,
                                             strlen(job->path), &document,
                                             &imported_id, &error) == MANO_OK;
    } else {
        job->ok = false;
    }

    (void)mano_settings_set_text(&job->document_json, document,
                                 document != NULL ? strlen(document) : 0U);

    (void)mano_settings_set_text(&job->imported_id, imported_id,
                                 imported_id != NULL ? strlen(imported_id)
                                                     : 0U);

    (void)mano_settings_set_text(&job->error, error,
                                 error != NULL ? strlen(error) : 0U);

    free(document);
    free(imported_id);
    free(error);
    atomic_store(&job->finished, true);
}

static void script_export_work(void *context) {
    package_worker_context_t *worker = context;
    mano_script_package_job_t *job = worker->job;
    const mano_game_hooks_t *hooks = worker->hooks;
    char *error = NULL;

    if (hooks->export_script != NULL && job->document_json != NULL) {
        job->ok = hooks->export_script(hooks->user, job->document_json,
                                       strlen(job->document_json), job->path,
                                       strlen(job->path), &error) == MANO_OK;
    } else {
        job->ok = false;
    }

    (void)mano_settings_set_text(&job->error, error,
                                 error != NULL ? strlen(error) : 0U);

    free(error);
    atomic_store(&job->finished, true);
}

static void submit_probe(mano_package_flow_t *flow) {
    if (flow->tasks == NULL || flow->import_job == NULL) {
        return;
    }

    package_worker_context_t *worker = calloc(1U, sizeof(*worker));

    if (worker == NULL) {
        return;
    }

    worker->hooks = flow->hooks;
    worker->job = flow->import_job;

    const mano_task_pool_job_t work = {probe_work, worker};
    const mano_task_pool_job_t discard = {NULL, worker};

    if (mano_task_pool_submit(flow->tasks, work, discard) != MANO_OK) {
        free(worker);
        flow->import_job->probe_ok = false;
        atomic_store(&flow->import_job->finished, true);
    }
}

static void submit_import(mano_package_flow_t *flow) {
    if (flow->tasks == NULL || flow->import_job == NULL) {
        return;
    }

    package_worker_context_t *worker = calloc(1U, sizeof(*worker));

    if (worker == NULL) {
        return;
    }

    worker->hooks = flow->hooks;
    worker->job = flow->import_job;

    const mano_task_pool_job_t work = {import_work, worker};
    const mano_task_pool_job_t discard = {NULL, worker};

    if (mano_task_pool_submit(flow->tasks, work, discard) != MANO_OK) {
        free(worker);
        flow->import_job->import_ok = false;
        atomic_store(&flow->import_job->finished, true);
    }
}

mano_package_flow_t *mano_package_flow_create(const mano_game_hooks_t *hooks,
                                              mano_task_pool_t *tasks) {
    if (hooks == NULL) {
        return NULL;
    }

    mano_package_flow_t *flow = calloc(1U, sizeof(*flow));

    if (flow == NULL) {
        return NULL;
    }

    flow->hooks = hooks;
    flow->tasks = tasks;
    flow->active_modal = MANO_PACKAGE_MODAL_NONE;
    return flow;
}

void mano_package_flow_destroy(mano_package_flow_t *flow) {
    if (flow == NULL) {
        return;
    }

    mano_package_flow_shutdown(flow);
    free(flow->message);
    free(flow->overwrite_text);
    free(flow);
}

void *mano_package_flow_owner(const mano_package_flow_t *flow) {
    return flow != NULL ? flow->hooks->user : NULL;
}

void mano_package_flow_close_modal(mano_package_flow_t *flow) {
    if (flow == NULL) {
        return;
    }

    if (flow->active_modal == MANO_PACKAGE_MODAL_IMPORT && flow->busy &&
        flow->import_job != NULL &&
        flow->import_job->stage == MANO_PACKAGE_STAGE_DECISION) {
        mano_package_flow_reset_import_job(flow);
        flow->busy = false;
    }

    flow->active_modal = MANO_PACKAGE_MODAL_NONE;
}

void mano_package_flow_confirm_overwrite(mano_package_flow_t *flow) {
    if (flow == NULL || flow->import_job == NULL ||
        flow->import_job->stage != MANO_PACKAGE_STAGE_DECISION) {
        return;
    }

    flow->import_job->overwrite_approved = true;
    flow->import_job->stage = MANO_PACKAGE_STAGE_IMPORT;
    atomic_store(&flow->import_job->finished, false);
    submit_import(flow);
}

void mano_package_flow_start_import(mano_package_flow_t *flow, const char *path,
                                    size_t path_size, mano_dialog_kind_t kind) {
    if (flow == NULL || path == NULL || path_size == 0U) {
        return;
    }

    mano_package_import_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return;
    }

    mano_package_import_job_init(job);
    (void)mano_settings_set_text(&job->path, path, path_size);
    job->kind = kind;
    mano_package_flow_reset_import_job(flow);
    flow->import_job = job;
    flow->busy = true;
    flow->active_modal = MANO_PACKAGE_MODAL_NONE;
    submit_probe(flow);
}

void mano_package_flow_poll_import(mano_package_flow_t *flow) {
    if (flow == NULL || flow->import_job == NULL) {
        return;
    }

    if (flow->tasks != NULL) {
        (void)mano_task_pool_poll(flow->tasks);
    }

    mano_package_import_job_t *job = flow->import_job;

    if (!atomic_load(&job->finished)) {
        return;
    }

    const mano_package_stage_t stage = job->stage;
    const bool probe_ok = job->probe_ok;
    const bool import_ok = job->import_ok;
    char *error = NULL;
    char *imported_id = NULL;

    (void)mano_settings_set_text(
        &error, job->probe_ok ? job->import_error : job->probe_error,
        job->probe_ok
            ? (job->import_error != NULL ? strlen(job->import_error) : 0U)
            : (job->probe_error != NULL ? strlen(job->probe_error) : 0U));

    (void)mano_settings_set_text(
        &imported_id, job->imported_id,
        job->imported_id != NULL ? strlen(job->imported_id) : 0U);

    const bool is_map = job->probe_is_map;
    const bool overwrite_approved = job->overwrite_approved;
    char *name = NULL;

    (void)mano_settings_set_text(&name, job->name,
                                 job->name != NULL ? strlen(job->name) : 0U);

    mano_package_flow_reset_import_job(flow);

    if (stage == MANO_PACKAGE_STAGE_PROBE) {
        if (!probe_ok) {
            flow->busy = false;
            set_message(flow, "packageErrorImport");

            (void)mano_settings_set_text(&flow->message, error,
                                         error != NULL ? strlen(error) : 0U);

            flow->active_modal = MANO_PACKAGE_MODAL_MESSAGE;
            ++flow->revision;
        } else if (overwrite_approved) {
            // A probe that arrived after an overwrite decision proceeds
            // straight to the import.
            flow->active_modal = MANO_PACKAGE_MODAL_NONE;
        } else {
            const char *key =
                is_map ? "dialogOverwriteMap" : "dialogOverwriteCharacter";

            const char *template_text =
                mano_locale_tr(mano_locale_instance(), key, strlen(key));

            const char *label = template_text != NULL ? template_text : "";

            (void)mano_settings_set_text(&flow->overwrite_text, label,
                                         strlen(label));

            if (name != NULL && *name != '\0') {
                (void)mano_settings_set_text(&flow->overwrite_text, name,
                                             strlen(name));
            }

            flow->active_modal = MANO_PACKAGE_MODAL_IMPORT;
            ++flow->revision;
        }
    } else if (stage == MANO_PACKAGE_STAGE_IMPORT) {
        flow->busy = false;
        ++flow->revision;

        if (import_ok) {
            set_message(flow, is_map ? "logPackageImportedMap"
                                     : "logPackageImportedCharacter");

            (void)mano_settings_set_text(&flow->message,
                                         name != NULL ? name : "",
                                         name != NULL ? strlen(name) : 0U);

            flow->active_modal = MANO_PACKAGE_MODAL_MESSAGE;
        } else {
            set_message(flow, "packageErrorImport");

            (void)mano_settings_set_text(&flow->message, error,
                                         error != NULL ? strlen(error) : 0U);

            flow->active_modal = MANO_PACKAGE_MODAL_MESSAGE;
        }
    }

    free(error);
    free(imported_id);
    free(name);
}

void mano_package_flow_poll_export(mano_package_flow_t *flow) {
    if (flow == NULL || flow->export_job == NULL) {
        return;
    }

    if (flow->tasks != NULL) {
        (void)mano_task_pool_poll(flow->tasks);
    }

    mano_package_export_job_t *job = flow->export_job;

    if (!atomic_load(&job->finished)) {
        return;
    }

    const bool ok = job->ok;
    char *error = NULL;

    (void)mano_settings_set_text(&error, job->error,
                                 job->error != NULL ? strlen(job->error) : 0U);

    mano_package_flow_reset_export_job(flow);
    flow->export_busy = false;
    ++flow->revision;

    if (ok) {
        set_message(flow, "packageExportOk");
    } else {
        set_message(flow, "packageErrorSave");

        (void)mano_settings_set_text(&flow->message, error,
                                     error != NULL ? strlen(error) : 0U);
    }

    flow->active_modal = MANO_PACKAGE_MODAL_MESSAGE;
    free(error);
}

void mano_package_flow_export_package(mano_package_flow_t *flow,
                                      const char *path, size_t path_size,
                                      mano_dialog_kind_t kind) {
    if (flow == NULL || path == NULL || path_size == 0U) {
        return;
    }

    mano_package_export_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return;
    }

    mano_package_export_job_init(job);
    (void)mano_settings_set_text(&job->path, path, path_size);
    job->kind = kind;
    mano_package_flow_reset_export_job(flow);
    flow->export_job = job;
    flow->export_busy = true;

    package_worker_context_t *worker = calloc(1U, sizeof(*worker));

    if (worker == NULL) {
        mano_package_flow_reset_export_job(flow);
        flow->export_busy = false;
        return;
    }

    const bool is_map = job->kind == MANO_DIALOG_KIND_MAP_EXPORT;

    if (flow->hooks->capture_package_export != NULL) {
        worker->snapshot =
            flow->hooks->capture_package_export(flow->hooks->user, is_map);
    }

    worker->hooks = flow->hooks;
    worker->job = job;
    const mano_task_pool_job_t work = {export_work, worker};
    const mano_task_pool_job_t discard = {NULL, worker};

    if (flow->tasks == NULL || worker->snapshot == NULL ||
        mano_task_pool_submit(flow->tasks, work, discard) != MANO_OK) {
        if (flow->hooks->release_package_export != NULL) {
            flow->hooks->release_package_export(flow->hooks->user,
                                                worker->snapshot);
        }

        free(worker);
        job->ok = false;
        atomic_store(&job->finished, true);
    }
}

void mano_package_flow_import_script_package(mano_package_flow_t *flow,
                                             const char *path,
                                             size_t path_size) {
    if (flow == NULL || flow->script_job != NULL || path == NULL ||
        path_size == 0U) {
        return;
    }

    mano_script_package_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        return;
    }

    mano_script_package_job_init(job);
    job->importing = true;
    (void)mano_settings_set_text(&job->path, path, path_size);
    flow->script_job = job;
    flow->busy = true;

    package_worker_context_t *worker = calloc(1U, sizeof(*worker));

    if (worker == NULL) {
        mano_package_flow_reset_script_job(flow);
        flow->busy = false;
        return;
    }

    worker->hooks = flow->hooks;
    worker->job = job;
    const mano_task_pool_job_t work = {script_import_work, worker};
    const mano_task_pool_job_t discard = {NULL, worker};

    if (flow->tasks == NULL ||
        mano_task_pool_submit(flow->tasks, work, discard) != MANO_OK) {
        free(worker);
        job->ok = false;
        atomic_store(&job->finished, true);
    }
}

void mano_package_flow_export_script_package(mano_package_flow_t *flow,
                                             const char *path,
                                             size_t path_size) {
    if (flow == NULL || flow->script_job != NULL || path == NULL ||
        path_size == 0U) {
        return;
    }

    if (flow->hooks->script_export_index == NULL) {
        return;
    }

    const size_t index = flow->hooks->script_export_index(flow->hooks->user);
    char *document = NULL;

    if (flow->hooks->script_document_json == NULL ||
        flow->hooks->script_document_json(flow->hooks->user, index,
                                          &document) != MANO_OK ||
        document == NULL) {
        if (flow->hooks->on_script_message != NULL) {
            const char *key = "scriptNoSelection";

            const char *message =
                mano_locale_tr(mano_locale_instance(), key, strlen(key));

            if (message != NULL) {
                flow->hooks->on_script_message(flow->hooks->user, message,
                                               strlen(message));
            }
        }

        free(document);
        return;
    }

    mano_script_package_job_t *job = calloc(1U, sizeof(*job));

    if (job == NULL) {
        free(document);
        return;
    }

    mano_script_package_job_init(job);
    job->importing = false;
    (void)mano_settings_set_text(&job->path, path, path_size);

    (void)mano_settings_set_text(&job->document_json, document,
                                 strlen(document));

    free(document);
    flow->script_job = job;
    flow->export_busy = true;

    package_worker_context_t *worker = calloc(1U, sizeof(*worker));

    if (worker == NULL) {
        mano_package_flow_reset_script_job(flow);
        flow->export_busy = false;
        return;
    }

    worker->hooks = flow->hooks;
    worker->job = job;
    const mano_task_pool_job_t work = {script_export_work, worker};
    const mano_task_pool_job_t discard = {NULL, worker};

    if (flow->tasks == NULL ||
        mano_task_pool_submit(flow->tasks, work, discard) != MANO_OK) {
        free(worker);
        job->ok = false;
        atomic_store(&job->finished, true);
    }
}

void mano_package_flow_poll_script_package(mano_package_flow_t *flow) {
    if (flow == NULL || flow->script_job == NULL) {
        return;
    }

    if (flow->tasks != NULL) {
        (void)mano_task_pool_poll(flow->tasks);
    }

    mano_script_package_job_t *job = flow->script_job;

    if (!atomic_load(&job->finished)) {
        return;
    }

    const bool importing = job->importing;
    const bool ok = job->ok;
    char *error = NULL;
    char *document = NULL;
    char *imported_id = NULL;

    (void)mano_settings_set_text(&error, job->error,
                                 job->error != NULL ? strlen(job->error) : 0U);

    (void)mano_settings_set_text(
        &document, job->document_json,
        job->document_json != NULL ? strlen(job->document_json) : 0U);

    (void)mano_settings_set_text(
        &imported_id, job->imported_id,
        job->imported_id != NULL ? strlen(job->imported_id) : 0U);

    mano_package_flow_reset_script_job(flow);
    flow->busy = false;
    flow->export_busy = false;

    if (importing && ok && flow->hooks->add_script_document != NULL) {
        flow->hooks->add_script_document(
            flow->hooks->user, document != NULL ? document : "",
            document != NULL ? strlen(document) : 0U,
            imported_id != NULL ? imported_id : "",
            imported_id != NULL ? strlen(imported_id) : 0U);
    }

    if (flow->hooks->on_script_message != NULL) {
        const char *key = NULL;

        if (!ok) {
            key = importing ? "scriptErrorInvalidPackage" : "scriptErrorSave";
        } else {
            key = importing ? "scriptImportOk" : "scriptExportOk";
        }

        const char *message =
            error != NULL && !ok
                ? error
                : mano_locale_tr(mano_locale_instance(), key, strlen(key));

        if (message != NULL) {
            flow->hooks->on_script_message(flow->hooks->user, message,
                                           strlen(message));
        }
    }

    free(error);
    free(document);
    free(imported_id);
}

void mano_package_flow_shutdown(mano_package_flow_t *flow) {
    if (flow == NULL) {
        return;
    }

    mano_package_flow_reset_script_job(flow);
    mano_package_flow_reset_export_job(flow);
    mano_package_flow_reset_import_job(flow);
    flow->busy = false;
    flow->export_busy = false;
}

mano_package_modal_t
mano_package_flow_active_modal(const mano_package_flow_t *flow) {
    return flow != NULL ? flow->active_modal : MANO_PACKAGE_MODAL_NONE;
}

void mano_package_flow_set_active_modal(mano_package_flow_t *flow,
                                        mano_package_modal_t value) {
    if (flow != NULL) {
        flow->active_modal = value;
    }
}

bool mano_package_flow_busy(const mano_package_flow_t *flow) {
    return flow != NULL && flow->busy;
}

void mano_package_flow_set_busy(mano_package_flow_t *flow, bool value) {
    if (flow != NULL) {
        flow->busy = value;
    }
}

bool mano_package_flow_export_busy(const mano_package_flow_t *flow) {
    return flow != NULL && flow->export_busy;
}

void mano_package_flow_set_export_busy(mano_package_flow_t *flow, bool value) {
    if (flow != NULL) {
        flow->export_busy = value;
    }
}

size_t mano_package_flow_revision(const mano_package_flow_t *flow) {
    return flow != NULL ? flow->revision : 0U;
}

void mano_package_flow_set_revision(mano_package_flow_t *flow, size_t value) {
    if (flow != NULL) {
        flow->revision = value;
    }
}

char **mano_package_flow_message(mano_package_flow_t *flow) {
    return flow != NULL ? &flow->message : NULL;
}

char **mano_package_flow_overwrite_text(mano_package_flow_t *flow) {
    return flow != NULL ? &flow->overwrite_text : NULL;
}

mano_package_import_job_t *
mano_package_flow_import_job(mano_package_flow_t *flow) {
    return flow != NULL ? flow->import_job : NULL;
}

mano_package_export_job_t *
mano_package_flow_export_job(mano_package_flow_t *flow) {
    return flow != NULL ? flow->export_job : NULL;
}

mano_script_package_job_t *
mano_package_flow_script_job(mano_package_flow_t *flow) {
    return flow != NULL ? flow->script_job : NULL;
}

void mano_package_flow_set_import_job(mano_package_flow_t *flow,
                                      const mano_package_import_job_t *job) {
    if (flow != NULL) {
        mano_package_flow_reset_import_job(flow);
        flow->import_job = job;
    }
}

void mano_package_flow_set_export_job(mano_package_flow_t *flow,
                                      const mano_package_export_job_t *job) {
    if (flow != NULL) {
        mano_package_flow_reset_export_job(flow);
        flow->export_job = job;
    }
}

void mano_package_flow_set_script_job(mano_package_flow_t *flow,
                                      const mano_script_package_job_t *job) {
    if (flow != NULL) {
        mano_package_flow_reset_script_job(flow);
        flow->script_job = job;
    }
}

void mano_package_flow_reset_import_job(mano_package_flow_t *flow) {
    if (flow != NULL) {
        mano_package_import_job_destroy(flow->import_job);
        flow->import_job = NULL;
    }
}

void mano_package_flow_reset_export_job(mano_package_flow_t *flow) {
    if (flow != NULL) {
        mano_package_export_job_destroy(flow->export_job);
        flow->export_job = NULL;
    }
}

void mano_package_flow_reset_script_job(mano_package_flow_t *flow) {
    if (flow != NULL) {
        mano_script_package_job_destroy(flow->script_job);
        flow->script_job = NULL;
    }
}

void mano_package_flow_set_tasks(mano_package_flow_t *flow,
                                 mano_task_pool_t *tasks) {
    if (flow != NULL) {
        flow->tasks = tasks;
    }
}
