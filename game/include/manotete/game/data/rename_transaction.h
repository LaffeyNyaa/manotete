#ifndef MANO_GAME_DATA_RENAME_TRANSACTION_H
#define MANO_GAME_DATA_RENAME_TRANSACTION_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/data/script_types.h"

typedef struct mano_store mano_store_t;

/// Rewrites and saves every script that refers to a renamed character or map.
/// @param data Store holding the in-memory library and its documents.
/// @param rename Borrowed id pair to follow.
/// @param characters True when the rename cascades to character references;
/// false cascades to map references.
/// @return True when the operation succeeded; false on refusal or failure.
bool mano_rename_transaction_save_script_renames(const mano_store_t *data,
                                                 const mano_id_pair_t *rename,
                                                 bool characters);

/// Puts every script back to its pre-edit snapshot and saves it again, so a
/// failed rename leaves no half-applied script state.
/// @param data Store holding the in-memory library and its documents.
/// @param scripts Pre-edit script snapshots used to restore state.
void mano_rename_transaction_restore_scripts(const mano_store_t *data,
                                             const mano_script_list_t *scripts);

#endif // MANO_GAME_DATA_RENAME_TRANSACTION_H
