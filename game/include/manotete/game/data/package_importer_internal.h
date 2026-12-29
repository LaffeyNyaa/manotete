#ifndef MANO_GAME_DATA_PACKAGE_IMPORTER_INTERNAL_H
#define MANO_GAME_DATA_PACKAGE_IMPORTER_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/data/model_types.h"
#include "manotete/game/data/package_import_types.h"
#include "manotete/game/data/package_types.h"

typedef struct mano_store mano_store_t;

/// Releases every string, path and payload of `plan`.
void mano_package_import_staging_destroy(mano_package_staging_t *plan);

/// Releases every path of `dirs`.
void mano_package_import_commit_dirs_destroy(mano_package_commit_dirs_t *dirs);

/// Rewrites the staged entity document's id, name and asset paths from
/// `prefixes`, replacing the payload it finds at the plan's entity path.
/// @return False when no entity document was staged or it could not be parsed.
bool mano_package_import_rewrite_payloads(mano_package_staging_t *plan,
                                          mano_package_kind_t kind,
                                          mano_path_prefix_pair_t prefixes,
                                          const char *destination);

/// Builds the hidden staging, backup and destination paths for one import.
bool mano_package_import_make_commit_dirs(const mano_store_t *data,
                                          const mano_package_slot_t *target,
                                          const char *id,
                                          mano_package_commit_dirs_t *dirs);

/// Writes every staged payload under `dirs->temporary_root` and swaps the
/// staged folder into the library, keeping a backup for rollback.
bool mano_package_import_commit(const mano_package_commit_dirs_t *dirs,
                                const mano_package_staging_t *plan);

#endif // MANO_GAME_DATA_PACKAGE_IMPORTER_INTERNAL_H
