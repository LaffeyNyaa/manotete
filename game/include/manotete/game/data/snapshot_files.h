#ifndef MANO_GAME_DATA_SNAPSHOT_FILES_H
#define MANO_GAME_DATA_SNAPSHOT_FILES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store_types.h"

typedef struct mano_store mano_store_t;

/// The characters a snapshot mirrors under `scripts/<script>/snapshot/`.
#define MANO_SNAPSHOT_CHARACTERS_FOLDER "characters"

/// The captured map's fixed folder; it is named for its role, not for the map
/// id, so a map rename moves no snapshot file.
#define MANO_SNAPSHOT_MAP_FOLDER "map"

/// @param script Script document owning the snapshot; must not be NULL.
/// @return OK and the snapshot folder relative to the user directory, which
/// the caller frees; ERR_INVALID or ERR_ALLOC.
mano_text_result_t
mano_snapshot_files_root(const mano_script_document_t *script);

/// @param script Script document owning the snapshot; must not be NULL.
/// @param id Borrowed character id the captured copy is filed under.
/// @param id_size Byte count of `id`.
/// @return OK and the captured character's folder relative to the user
/// directory, which the caller frees; ERR_INVALID or ERR_ALLOC.
mano_text_result_t
mano_snapshot_files_character_prefix(const mano_script_document_t *script,
                                     const char *id, size_t id_size);

/// @param items Captured characters to search; may be NULL.
/// @param id Borrowed character id.
/// @param id_size Byte count of `id`.
/// @return The captured entry, or NULL when the snapshot lacks it.
const mano_character_t *
mano_snapshot_files_find_character_const(const mano_character_list_t *items,
                                         const char *id, size_t id_size);

/// @param items Captured characters to search; may be NULL.
/// @param id Borrowed character id.
/// @param id_size Byte count of `id`.
/// @return The captured entry, or NULL when the snapshot lacks it.
mano_character_t *
mano_snapshot_files_find_character(const mano_character_list_t *items,
                                   const char *id, size_t id_size);

/// Writes one document file, creating its parent folders first; false when the
/// write fails, which leaves the previous copy standing.
/// @param path Game-form path using forward slashes.
/// @param path_size Byte count of `path`.
/// @param text Borrowed UTF-8 text.
/// @param text_size Byte count of `text`.
/// @return True when the document landed.
bool mano_snapshot_files_write_document_file(const char *path, size_t path_size,
                                             const char *text,
                                             size_t text_size);

/// Copies the library files one captured character stands for, keeping the
/// snapshot's copies in step with the entries the merge just refreshed.
/// @param data Store holding the library; must not be NULL.
/// @param local Library entity as currently stored, before capture.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @param prefix_size Byte count of `prefix`.
void mano_snapshot_files_copy_character_files(const mano_store_t *data,
                                              const mano_character_t *local,
                                              const char *prefix,
                                              size_t prefix_size);

/// @param data Store holding the library; must not be NULL.
/// @param local Library entity as currently stored, before capture.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @param prefix_size Byte count of `prefix`.
void mano_snapshot_files_copy_map_files(const mano_store_t *data,
                                        const mano_map_t *local,
                                        const char *prefix, size_t prefix_size);

/// Merges every referenced character into the snapshot; a character the
/// library lost keeps its captured copy untouched.
/// @param merged Snapshot to update; must not be NULL.
/// @param library Read-only captured source list; may be NULL.
/// @param script Script document being edited or exported; must not be NULL.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @param prefix_size Byte count of `prefix`.
/// @return True when the snapshot's cast changed.
bool mano_snapshot_files_merge_snapshot_characters(
    mano_script_snapshot_t *merged, const mano_character_list_t *library,
    const mano_script_document_t *script, const char *prefix,
    size_t prefix_size);

/// Merges the bound map: the scenes stay frozen so the stored `map_scene`
/// indices keep naming the same pictures, and only the music list follows the
/// library, adding new tracks without dropping ones the library deleted.
/// @param merged Snapshot to update; must not be NULL.
/// @param script Script document being edited or exported; must not be NULL.
/// @param local_map Borrowed library map, or NULL when absent.
/// @param prefix Snapshot file prefix distinguishing captured copies.
/// @param prefix_size Byte count of `prefix`.
/// @return True when the snapshot's map changed.
bool mano_snapshot_files_merge_snapshot_map(
    mano_script_snapshot_t *merged, const mano_script_document_t *script,
    const mano_map_t *local_map, const char *prefix, size_t prefix_size);

#endif // MANO_GAME_DATA_SNAPSHOT_FILES_H
