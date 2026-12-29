#ifndef MANO_GAME_CORE_PACKAGE_FLOW_TYPES_H
#define MANO_GAME_CORE_PACKAGE_FLOW_TYPES_H

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/dialog_host_types.h"

/// Which package dialog currently blocks the screen.
typedef enum mano_package_modal {
    MANO_PACKAGE_MODAL_NONE = 0,
    MANO_PACKAGE_MODAL_MESSAGE,
    MANO_PACKAGE_MODAL_IMPORT,
    MANO_PACKAGE_MODAL_OVERWRITE,
} mano_package_modal_t;

typedef enum mano_package_stage {
    MANO_PACKAGE_STAGE_PROBE = 0,
    MANO_PACKAGE_STAGE_DECISION,
    MANO_PACKAGE_STAGE_IMPORT,
    MANO_PACKAGE_STAGE_DONE,
} mano_package_stage_t;

/// One map or character package import carried out off the main thread.
/// Every text pointer is owned, NUL-terminated, and NULL when empty.
typedef struct mano_package_import_job {
    mano_package_stage_t stage;
    mano_dialog_kind_t kind;
    char *path;
    char *id;
    char *name;
    bool probe_is_map;
    bool probe_ok;
    char *probe_error;
    bool overwrite_approved;
    bool import_ok;
    char *import_error;
    char *imported_id;
    atomic_bool finished;
} mano_package_import_job_t;

/// One map or character package export carried out off the main thread.
typedef struct mano_package_export_job {
    mano_dialog_kind_t kind;
    char *path;
    bool ok;
    char *error;
    atomic_bool finished;
} mano_package_export_job_t;

/// One script package import or export carried out off the main thread. The
/// import writes files only; the main thread adds the staged document to the
/// store, because a worker must never touch the list the UI reads.
typedef struct mano_script_package_job {
    bool importing;
    bool ok;
    char *error;
    char *imported_id;
    char *path;
    char *document_json;
    atomic_bool finished;
} mano_script_package_job_t;

/// Initializes an import job to its empty state.
void mano_package_import_job_init(mano_package_import_job_t *job);

/// Releases every string owned by an import job and zeroes it.
void mano_package_import_job_destroy(mano_package_import_job_t *job);

/// Initializes an export job to its empty state.
void mano_package_export_job_init(mano_package_export_job_t *job);

/// Releases every string owned by an export job and zeroes it.
void mano_package_export_job_destroy(mano_package_export_job_t *job);

/// Initializes a script package job to its empty state.
void mano_script_package_job_init(mano_script_package_job_t *job);

/// Releases every string owned by a script package job and zeroes it.
void mano_script_package_job_destroy(mano_script_package_job_t *job);

#endif // MANO_GAME_CORE_PACKAGE_FLOW_TYPES_H
