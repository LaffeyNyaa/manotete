#ifndef MANO_GAME_CORE_PACKAGE_FLOW_H
#define MANO_GAME_CORE_PACKAGE_FLOW_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/task_pool.h"
#include "manotete/game/core/dialog_host_types.h"
#include "manotete/game/core/hooks.h"
#include "manotete/game/core/package_flow_types.h"

/// Owns map, character and script package jobs and their modal state.
typedef struct mano_package_flow mano_package_flow_t;

/// Creates a flow submitting jobs to `tasks` and reporting through `hooks`.
mano_package_flow_t *mano_package_flow_create(const mano_game_hooks_t *hooks,
                                              mano_task_pool_t *tasks);

/// Releases the flow and any jobs it still owns. NULL is a no-op.
void mano_package_flow_destroy(mano_package_flow_t *flow);

/// @return The owner context carried by `hooks`.
void *mano_package_flow_owner(const mano_package_flow_t *flow);

/// Closes the active package dialog and cancels a pending import when needed.
void mano_package_flow_close_modal(mano_package_flow_t *flow);

/// Approves an overwrite and submits the pending package import.
void mano_package_flow_confirm_overwrite(mano_package_flow_t *flow);

/// Starts a map or character package import from a chosen path.
void mano_package_flow_start_import(mano_package_flow_t *flow, const char *path,
                                    size_t path_size, mano_dialog_kind_t kind);

/// Collects a finished package probe or import on the main thread.
void mano_package_flow_poll_import(mano_package_flow_t *flow);

/// Collects a finished package export on the main thread.
void mano_package_flow_poll_export(mano_package_flow_t *flow);

/// Writes a map or character package to the chosen path.
void mano_package_flow_export_package(mano_package_flow_t *flow,
                                      const char *path, size_t path_size,
                                      mano_dialog_kind_t kind);

/// Starts a script package import on the worker pool.
void mano_package_flow_import_script_package(mano_package_flow_t *flow,
                                             const char *path,
                                             size_t path_size);

/// Starts a script package export on the worker pool.
void mano_package_flow_export_script_package(mano_package_flow_t *flow,
                                             const char *path,
                                             size_t path_size);

/// Collects a finished script package job and shows its result.
void mano_package_flow_poll_script_package(mano_package_flow_t *flow);

/// Releases worker-owned jobs once the worker pools have been joined.
void mano_package_flow_shutdown(mano_package_flow_t *flow);

/// Rebinds the worker pool after the game creates its pools.
void mano_package_flow_set_tasks(mano_package_flow_t *flow,
                                 mano_task_pool_t *tasks);

mano_package_modal_t
mano_package_flow_active_modal(const mano_package_flow_t *flow);

void mano_package_flow_set_active_modal(mano_package_flow_t *flow,
                                        mano_package_modal_t value);

bool mano_package_flow_busy(const mano_package_flow_t *flow);
void mano_package_flow_set_busy(mano_package_flow_t *flow, bool value);
bool mano_package_flow_export_busy(const mano_package_flow_t *flow);
void mano_package_flow_set_export_busy(mano_package_flow_t *flow, bool value);
size_t mano_package_flow_revision(const mano_package_flow_t *flow);
void mano_package_flow_set_revision(mano_package_flow_t *flow, size_t value);

/// @return Borrowed mutable text slot holding the modal message; replace with
/// `mano_settings_set_text` after freeing the previous value.
char **mano_package_flow_message(mano_package_flow_t *flow);

char **mano_package_flow_overwrite_text(mano_package_flow_t *flow);

/// @return Borrowed job pointer owned by the flow, or NULL.
mano_package_import_job_t *
mano_package_flow_import_job(mano_package_flow_t *flow);

mano_package_export_job_t *
mano_package_flow_export_job(mano_package_flow_t *flow);

mano_script_package_job_t *
mano_package_flow_script_job(mano_package_flow_t *flow);

/// Transfers ownership of a heap-allocated job to the flow.
void mano_package_flow_set_import_job(mano_package_flow_t *flow,
                                      const mano_package_import_job_t *job);

void mano_package_flow_set_export_job(mano_package_flow_t *flow,
                                      const mano_package_export_job_t *job);

void mano_package_flow_set_script_job(mano_package_flow_t *flow,
                                      const mano_script_package_job_t *job);

void mano_package_flow_reset_import_job(mano_package_flow_t *flow);
void mano_package_flow_reset_export_job(mano_package_flow_t *flow);
void mano_package_flow_reset_script_job(mano_package_flow_t *flow);

#endif // MANO_GAME_CORE_PACKAGE_FLOW_H
