#ifndef MANO_GAME_DATA_STORAGE_JSON_H
#define MANO_GAME_DATA_STORAGE_JSON_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/game/data/model_types.h"

/// Reading and writing character.json and map.json documents.

/// Parses `file_name` inside `directory`; one damaged entity never stops the
/// whole load.
/// @param directory Borrowed directory path.
/// @param directory_size Byte count of `directory`.
/// @param file_name Borrowed document file name.
/// @param file_name_size Byte count of `file_name`.
/// @param out Receives the owned root node on success, otherwise untouched.
/// @return OK, ERR_NOT_FOUND when absent or unreadable, ERR_PARSE on invalid
/// JSON, or ERR_ALLOC.
mano_status_t mano_storage_json_read_document(const char *directory,
                                              size_t directory_size,
                                              const char *file_name,
                                              size_t file_name_size,
                                              mano_json_t **out);

/// Parses a full character document the way character.json stores it, taking
/// `id` as the folder id the paths self-heal towards.
/// @param root JSON root to read; may be NULL.
/// @param id Borrowed folder id.
/// @param id_size Byte count of `id`.
/// @param out Receives the character on success, replacing its contents.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_storage_json_character_from_json(const mano_json_t *root,
                                                    const char *id,
                                                    size_t id_size,
                                                    mano_character_t *out);

/// Parses a full map document the way map.json stores it.
/// @param root JSON root to read; may be NULL.
/// @param id Borrowed folder id.
/// @param id_size Byte count of `id`.
/// @param out Receives the map on success, replacing its contents.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_storage_json_map_from_json(const mano_json_t *root,
                                              const char *id, size_t id_size,
                                              mano_map_t *out);

/// Writes a map as map.json stores it, the shape the library, the script
/// snapshot and the package manifests all share.
/// @param map_data Map to write; must not be NULL.
/// @return The owned JSON object, or NULL on allocation failure.
mano_json_t *mano_storage_json_map_document_to_json(const mano_map_t *map_data);

/// Parses `<directory>/character.json` and reports whether paths or legacy
/// framing were repaired.
/// @param directory Borrowed directory path.
/// @param directory_size Byte count of `directory`.
/// @param id Borrowed folder id.
/// @param id_size Byte count of `id`.
/// @param out Receives the character on success, replacing its contents.
/// @param changed Receives whether a repair was applied; may be NULL.
/// @return OK, ERR_NOT_FOUND, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_storage_json_parse_character(const char *directory,
                                                size_t directory_size,
                                                const char *id, size_t id_size,
                                                mano_character_t *out,
                                                const bool *changed);

/// Parses `<directory>/map.json` and reports whether paths were repaired.
/// @param directory Borrowed directory path.
/// @param directory_size Byte count of `directory`.
/// @param id Borrowed folder id.
/// @param id_size Byte count of `id`.
/// @param out Receives the map on success, replacing its contents.
/// @param changed Receives whether a repair was applied; may be NULL.
/// @return OK, ERR_NOT_FOUND, ERR_INVALID, or ERR_ALLOC.
mano_status_t mano_storage_json_parse_map(const char *directory,
                                          size_t directory_size, const char *id,
                                          size_t id_size, mano_map_t *out,
                                          const bool *changed);

#endif // MANO_GAME_DATA_STORAGE_JSON_H
