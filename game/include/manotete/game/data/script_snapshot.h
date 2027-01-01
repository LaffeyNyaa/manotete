#ifndef MANO_GAME_DATA_SCRIPT_SNAPSHOT_H
#define MANO_GAME_DATA_SCRIPT_SNAPSHOT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/data/script_types.h"

typedef struct mano_store mano_store_t;

/// The sidecar layout a script keeps its snapshot under, relative to the user
/// directory: `scripts/<id>/snapshot/`.
#define MANO_SCRIPT_SNAPSHOT_FOLDER "snapshot"

/// Reads the snapshot sidecars of one script into its document; a missing or
/// damaged sidecar reads as absent, because an old script has none and a
/// damaged one still leaves the library fallback usable.
/// @param data Store holding the library; must not be NULL.
/// @param script Script document to populate; must not be NULL.
void mano_script_snapshot_load(const mano_store_t *data,
                               mano_script_document_t *script);

/// Merges the local state of every referenced character and the bound map into
/// the script's snapshot, keeping entries the library lost, and materializes
/// the changed sidecars with their files.
/// @param data Store holding the library; must not be NULL.
/// @param script Script document to sync; must not be NULL.
/// @return True when the snapshot changed.
bool mano_script_snapshot_sync(const mano_store_t *data,
                               mano_script_document_t *script);

/// Writes the snapshot documents of one script without touching its asset
/// files, for load-time path repair and package import.
/// @param data Store holding the library; must not be NULL.
/// @param script Script document whose snapshot is written; must not be NULL.
/// @return True when every document landed.
bool mano_script_snapshot_write(const mano_store_t *data,
                                const mano_script_document_t *script);

/// Repoints one character entry inside the snapshot after its library folder
/// moved; the caller renames the sidecar folder first.
/// @param script Script document to update; must not be NULL.
/// @param rename Owned old and new ids.
void mano_script_snapshot_rename_character(const mano_script_document_t *script,
                                           const mano_id_pair_t *rename);

/// Repoints the snapshot's bound map after its library folder moved.
/// @param script Script document to update; must not be NULL.
/// @param rename Owned old and new ids.
void mano_script_snapshot_rename_map(const mano_script_document_t *script,
                                     const mano_id_pair_t *rename);

/// @param script Script document to inspect; must not be NULL.
/// @param id Borrowed character id.
/// @param id_size Byte count of `id`.
/// @return True when the snapshot holds a character with that id.
bool mano_script_snapshot_has_character(const mano_script_document_t *script,
                                        const char *id, size_t id_size);

/// Moves one captured character's sidecar folder to its renamed id, under the
/// script folder named by `script_id`.
/// @param data Store holding the library; must not be NULL.
/// @param script_id Borrowed script folder id.
/// @param script_id_size Byte count of `script_id`.
/// @param rename Owned old and new ids.
/// @return False when the folder exists but refuses to move.
bool mano_script_snapshot_rename_character_folder(const mano_store_t *data,
                                                  const char *script_id,
                                                  size_t script_id_size,
                                                  const mano_id_pair_t *rename);

/// Parses a packaged snapshot character document and repaths its files from
/// the pair's old script prefix to the new one, rewriting the root in place.
/// @param root JSON document to rewrite in place; must not be NULL.
/// @param id Borrowed character id to read.
/// @param id_size Byte count of `id`.
/// @param prefixes Old and new folder prefix.
/// @return False when the root does not parse, leaving it untouched.
bool mano_script_snapshot_rewrite_character_json(
    mano_json_t *root, const char *id, size_t id_size,
    mano_path_prefix_pair_t prefixes);

/// The map form of the character repath for packaged `snapshot/map/map.json`.
/// @param root JSON document to rewrite in place; must not be NULL.
/// @param prefixes Old and new folder prefix.
/// @return False when the root does not parse, leaving it untouched.
bool mano_script_snapshot_rewrite_map_json(mano_json_t *root,
                                           mano_path_prefix_pair_t prefixes);

#endif // MANO_GAME_DATA_SCRIPT_SNAPSHOT_H
