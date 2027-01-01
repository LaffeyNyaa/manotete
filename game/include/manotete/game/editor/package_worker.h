#ifndef MANO_GAME_EDITOR_PACKAGE_WORKER_H
#define MANO_GAME_EDITOR_PACKAGE_WORKER_H

#include <stddef.h>

#include "manotete/game/core/dialog_host_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_package_flow mano_package_flow_t;

/// Thin wrappers over the shared package flow: they keep the editor-facing
/// entry points aligned with the game's package dialog while the worker logic
/// lives in the flow.

/// @param flow Flow holding the shared jobs and busy flags.
/// @param owner Game whose store and editors the jobs touch.
void mano_package_worker_close_modal(const mano_package_flow_t *flow,
                                     const mano_game_t *owner);

void mano_package_worker_confirm_overwrite(const mano_package_flow_t *flow,
                                           const mano_game_t *owner);

void mano_package_worker_start_import(const mano_package_flow_t *flow,
                                      const mano_game_t *owner,
                                      const char *path, size_t path_size,
                                      mano_dialog_kind_t kind);

void mano_package_worker_poll_import(const mano_package_flow_t *flow,
                                     const mano_game_t *owner);

void mano_package_worker_poll_export(const mano_package_flow_t *flow,
                                     const mano_game_t *owner);

void mano_package_worker_export_package(const mano_package_flow_t *flow,
                                        const mano_game_t *owner,
                                        const char *path, size_t path_size,
                                        mano_dialog_kind_t kind);

#endif // MANO_GAME_EDITOR_PACKAGE_WORKER_H
