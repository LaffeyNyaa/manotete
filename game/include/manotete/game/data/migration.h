#ifndef MANO_GAME_DATA_MIGRATION_H
#define MANO_GAME_DATA_MIGRATION_H

#include "manotete/game/data/store_types.h"

typedef struct mano_store mano_store_t;

/// Brings a just-loaded library onto the id-is-display-name layout, moving
/// folders through a journal that rolls back on failure.
/// @param data Store holding the in-memory library and its documents.
/// @return The folder renames that were applied; empty when nothing changed or
/// the migration rolled back. The caller releases every pair in `characters`.
mano_startup_renames_t mano_migration_migrate_store(const mano_store_t *data);

#endif // MANO_GAME_DATA_MIGRATION_H
