#include <stddef.h>

#include "manotete/game/editor/import_flow.h"

void mano_import_flow_dispatch_start(const mano_game_t *owner,
                                     mano_dialog_kind_t kind, const char *path,
                                     size_t path_size) {
    mano_import_flow_t *flow = mano_import_flow_create(owner);

    if (flow == NULL) {
        return;
    }

    mano_import_flow_start(flow, kind, path, path_size);
    mano_import_flow_destroy(flow);
}

void mano_import_flow_dispatch_poll(const mano_game_t *owner) {
    mano_import_flow_t *flow = mano_import_flow_create(owner);

    if (flow == NULL) {
        return;
    }

    mano_import_flow_poll(flow);
    mano_import_flow_destroy(flow);
}
