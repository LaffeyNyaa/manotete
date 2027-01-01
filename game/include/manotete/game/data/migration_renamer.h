#ifndef MANO_GAME_DATA_MIGRATION_RENAMER_H
#define MANO_GAME_DATA_MIGRATION_RENAMER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store_types.h"

typedef struct mano_store mano_store_t;
typedef struct mano_migration_transaction mano_migration_transaction_t;

/// A name from `base` that no folded name in `taken` occupies, recorded so a
/// later call cannot claim it twice.
/// @param taken Folded names this migration already claimed, extended on
/// success.
/// @param base Borrowed name the candidate is derived from.
/// @param base_size Byte count of `base`.
/// @param out Receives the claimed name, which the caller frees; untouched on
/// failure.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_migration_renamer_unique_name(const mano_asset_list_t *taken,
                                                 const char *base,
                                                 size_t base_size, char **out);

/// @param item Character to inspect; must not be NULL.
/// @param desired Borrowed desired name.
/// @param desired_size Byte count of `desired`.
/// @return True when the id or the display name has to change.
bool mano_migration_renamer_character_name_changed(const mano_character_t *item,
                                                   const char *desired,
                                                   size_t desired_size);

/// @param item Map to inspect; must not be NULL.
/// @param desired Borrowed desired name.
/// @param desired_size Byte count of `desired`.
/// @return True when the id or the display name has to change.
bool mano_migration_renamer_map_name_changed(const mano_map_t *item,
                                             const char *desired,
                                             size_t desired_size);

/// @param item Script to inspect; must not be NULL.
/// @param desired Borrowed desired name.
/// @param desired_size Byte count of `desired`.
/// @return True when the id or the display name has to change.
bool mano_migration_renamer_script_name_changed(
    const mano_script_document_t *item, const char *desired,
    size_t desired_size);

/// Queues the folder renames the plan implies; a failing stage rolls the whole
/// journal back so no half-renamed library survives.
/// @param data Store holding the library; must not be NULL.
/// @param journal Borrowed transaction supplied by the caller; must not be
/// NULL.
/// @param category Borrowed library folder, e.g. `characters`.
/// @param category_size Byte count of `category`.
/// @param ids Current ids, one per entity.
/// @param desired Desired names, one per entity, same count as `ids`.
/// @return True when every folder moved; false after rolling back.
bool mano_migration_renamer_stage_folder_moves(
    const mano_store_t *data, const mano_migration_transaction_t *journal,
    const char *category, size_t category_size, const mano_asset_list_t *ids,
    const mano_asset_list_t *desired);

/// Repoints one character's paths and saves it under the desired name.
/// @param data Store holding the library; must not be NULL.
/// @param item Character to rename, modified in place.
/// @param desired Borrowed desired name.
/// @param desired_size Byte count of `desired`.
/// @return True when its document was written.
bool mano_migration_renamer_rename_character(const mano_store_t *data,
                                             const mano_character_t *item,
                                             const char *desired,
                                             size_t desired_size);

/// Repoints one map's paths and saves it under the desired name.
/// @param data Store holding the library; must not be NULL.
/// @param item Map to rename, modified in place.
/// @param desired Borrowed desired name.
/// @param desired_size Byte count of `desired`.
/// @return True when its document was written.
bool mano_migration_renamer_rename_map(const mano_store_t *data,
                                       const mano_map_t *item,
                                       const char *desired,
                                       size_t desired_size);

/// A script persists when either its own name moved or a character or map it
/// references did, and its snapshot follows the same renames.
/// @param data Store holding the library; must not be NULL.
/// @param item Script to rename, modified in place.
/// @param desired Borrowed desired name.
/// @param desired_size Byte count of `desired`.
/// @param characters Character id renames to follow; may be NULL.
/// @param maps Map id renames to follow; may be NULL.
/// @return True when the operation succeeded; false on refusal or failure.
bool mano_migration_renamer_rename_script(const mano_store_t *data,
                                          const mano_script_document_t *item,
                                          const char *desired,
                                          size_t desired_size,
                                          const mano_id_pair_list_t *characters,
                                          const mano_id_pair_list_t *maps);

#endif // MANO_GAME_DATA_MIGRATION_RENAMER_H
