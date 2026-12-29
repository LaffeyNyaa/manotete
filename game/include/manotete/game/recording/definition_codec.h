#ifndef MANO_GAME_RECORDING_DEFINITION_CODEC_H
#define MANO_GAME_RECORDING_DEFINITION_CODEC_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/game/data/model_types.h"
#include "manotete/game/recording/definition_types.h"

/// -1 is the contract value for "no spawn scene" in the package JSON on disk;
/// in memory the field is a separate presence flag.
#define MANO_DEFINITION_NO_SPAWN_SCENE_JSON (-1)

/// Decodes one scene object, replacing `out` only on success.
bool mano_definition_codec_scene_from_json(const mano_json_t *value,
                                           mano_scene_t *out);

/// Decodes one music track object, replacing `out` only on success.
bool mano_definition_codec_music_from_json(const mano_json_t *value,
                                           mano_music_track_t *out);

/// Decodes one character line, replacing `out` only on success.
bool mano_definition_codec_character_from_line(const char *line, size_t size,
                                               mano_character_t *out);

/// @return The JSON object for `value`, or NULL on allocation failure; caller
/// owns it.
mano_json_t *mano_definition_codec_scene_to_json(const mano_scene_t *value);

/// @return The JSON object for `value`, or NULL on allocation failure; caller
/// owns it.
mano_json_t *
mano_definition_codec_music_to_json(const mano_music_track_t *value);

/// @return The JSON object for `value`, or NULL on allocation failure; caller
/// owns it.
mano_json_t *
mano_definition_codec_character_to_json(const mano_character_t *value);

/// Reads one JSON array of scenes under `key`, leaving `out` untouched when the
/// key is absent and failing on any element the parser rejects.
bool mano_definition_codec_read_scenes(const mano_json_t *root, const char *key,
                                       size_t key_size, mano_scene_list_t *out);

/// Reads one JSON array of music tracks under `key`, leaving `out` untouched
/// when the key is absent and failing on any element the parser rejects.
bool mano_definition_codec_read_musics(const mano_json_t *root, const char *key,
                                       size_t key_size,
                                       mano_music_track_list_t *out);

#endif // MANO_GAME_RECORDING_DEFINITION_CODEC_H
