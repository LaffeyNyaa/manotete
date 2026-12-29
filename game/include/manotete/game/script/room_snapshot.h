#ifndef MANO_GAME_SCRIPT_ROOM_SNAPSHOT_H
#define MANO_GAME_SCRIPT_ROOM_SNAPSHOT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/script/room_snapshot_types.h"

typedef struct mano_store mano_store_t;
typedef struct mano_map mano_map_t;
typedef struct mano_script_document mano_script_document_t;

/// The fixed archive name of the room snapshot's root manifest.
#define MANO_ROOM_SNAPSHOT_MANIFEST "snapshot.json"

/// The file-count and uncompressed-size bounds the room server enforces.
#define MANO_ROOM_SNAPSHOT_MAX_ENTRIES 4096U
#define MANO_ROOM_SNAPSHOT_MAX_BYTES (256ULL * 1024ULL * 1024ULL)

/// Copies the library state a snapshot needs; the caller takes it on the main
/// thread and hands the copy to the builder worker.
/// @param data Store holding the library; must not be NULL.
/// @param out Receives the owned copy on success.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t
mano_room_snapshot_capture_source(const mano_store_t *data,
                                  mano_room_snapshot_source_t *out);

/// Selects the asset files the snapshot needs, mirroring the host's publishing
/// set.
/// @param script Script the snapshot plays; must not be NULL.
/// @param bound_map Bound map, or NULL.
/// @param characters Borrowed character array.
/// @param character_count Number of characters.
/// @param out Receives the distinct planned files, replacing its contents.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_room_snapshot_files(const mano_script_document_t *script,
                                       const mano_map_t *bound_map,
                                       const mano_character_t *characters,
                                       size_t character_count,
                                       mano_room_snapshot_file_list_t *out);

/// Packs the named library script and everything it references into one ZIP.
/// @param source Copied library state; must not be NULL.
/// @param script_name Borrowed display name or id of the script.
/// @param script_name_size Byte count of `script_name`.
/// @param output_path Borrowed destination archive path.
/// @param output_path_size Byte count of `output_path`.
/// @return Outcome; on failure `detail` names the cause.
mano_room_snapshot_result_t
mano_room_snapshot_build(const mano_room_snapshot_source_t *source,
                         const char *script_name, size_t script_name_size,
                         const char *output_path, size_t output_path_size);

#endif // MANO_GAME_SCRIPT_ROOM_SNAPSHOT_H
