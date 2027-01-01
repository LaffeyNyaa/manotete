#include "manotete/game/editor/package_worker.h"

#include <stddef.h>

#include "manotete/game/core/package_flow.h"

void mano_package_worker_close_modal(const mano_package_flow_t *flow,
                                     const mano_game_t *owner) {
    (void)owner;
    mano_package_flow_close_modal(flow);
}

void mano_package_worker_confirm_overwrite(const mano_package_flow_t *flow,
                                           const mano_game_t *owner) {
    (void)owner;
    mano_package_flow_confirm_overwrite(flow);
}

void mano_package_worker_start_import(const mano_package_flow_t *flow,
                                      const mano_game_t *owner,
                                      const char *path, size_t path_size,
                                      mano_dialog_kind_t kind) {
    (void)owner;
    mano_package_flow_start_import(flow, path, path_size, kind);
}

void mano_package_worker_poll_import(const mano_package_flow_t *flow,
                                     const mano_game_t *owner) {
    (void)owner;
    mano_package_flow_poll_import(flow);
}

void mano_package_worker_poll_export(const mano_package_flow_t *flow,
                                     const mano_game_t *owner) {
    (void)owner;
    mano_package_flow_poll_export(flow);
}

void mano_package_worker_export_package(const mano_package_flow_t *flow,
                                        const mano_game_t *owner,
                                        const char *path, size_t path_size,
                                        mano_dialog_kind_t kind) {
    (void)owner;
    mano_package_flow_export_package(flow, path, path_size, kind);
}
