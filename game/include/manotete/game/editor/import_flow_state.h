#ifndef MANO_GAME_EDITOR_IMPORT_FLOW_STATE_H
#define MANO_GAME_EDITOR_IMPORT_FLOW_STATE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/dialog_host_types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/editor/editor_types.h"
#include "manotete/game/editor/import_flow.h"
#include "manotete/game/editor/import_flow_types.h"

/// Private handle shared by the import flow translation units.
struct mano_import_flow {
    mano_game_t *owner;
};

/// Helpers shared between target resolution and result application.
void mano_import_spec_destroy(mano_import_target_spec_t *spec);

void mano_import_show_error(const mano_game_t *owner, const char *reason);
const char *mano_import_file_name(const char *path);

const char *mano_import_join_literal(char **out, const char *left,
                                     const char *right);

const char *mano_import_target(const char *directory, const char *name,
                               const mano_file_name_parts_t *parts,
                               char **owned);

const mano_import_kind_entry_t *mano_import_entry_for(mano_dialog_kind_t kind);

#endif // MANO_GAME_EDITOR_IMPORT_FLOW_STATE_H
