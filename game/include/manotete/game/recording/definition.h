#ifndef MANO_GAME_RECORDING_DEFINITION_H
#define MANO_GAME_RECORDING_DEFINITION_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/recording/definition_types.h"

/// List of owned character definitions read from `characters.jsonl`.
typedef struct mano_character_definition_list {
    mano_recording_character_definition_t *items;
    size_t count;
    size_t capacity;
} mano_character_definition_list_t;

/// Resolves a path relative to the recording's assets directory.
/// @return OK and the owned path, which the caller frees.
mano_text_result_t mano_definition_asset_path(const char *directory,
                                              size_t directory_size,
                                              const char *rel, size_t rel_size);

/// Resolves a path relative to the recording's voices directory.
/// @return OK and the owned path, which the caller frees.
mano_text_result_t mano_definition_voice_path(const char *directory,
                                              size_t directory_size,
                                              const char *rel, size_t rel_size);

/// Initializes an empty map definition.
void mano_recording_map_definition_init(mano_recording_map_definition_t *out);

/// Releases the owned texts and lists of `value` and resets it.
void mano_recording_map_definition_destroy(
    mano_recording_map_definition_t *value);

/// Releases every character in `list` and its item block; NULL is a no-op.
void mano_character_definition_list_destroy(
    mano_character_definition_list_t *list);

/// Reads `map.json` of `directory`, replacing `out`.
bool mano_definition_read_map(const char *directory, size_t directory_size,
                              mano_recording_map_definition_t *out,
                              char **error);

/// Writes `map.json` of `directory`.
bool mano_definition_write_map(const char *directory, size_t directory_size,
                               const mano_recording_map_definition_t *value,
                               char **error);

/// Appends one character definition to `characters.jsonl`; a failed append
/// leaves the log unchanged.
bool mano_definition_append_character(
    const char *directory, size_t directory_size,
    const mano_recording_character_definition_t *value, char **error);

/// Reads every character definition of `directory`, replacing `out`.
bool mano_definition_read_characters(const char *directory,
                                     size_t directory_size,
                                     mano_character_definition_list_t *out,
                                     char **error);

#endif // MANO_GAME_RECORDING_DEFINITION_H
