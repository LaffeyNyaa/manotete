#ifndef MANO_GAME_DATA_MODEL_JSON_H
#define MANO_GAME_DATA_MODEL_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/json.h"
#include "manotete/game/data/model_types.h"

/// The JSON shape a stored character, map scene or music track keeps across
/// character.json, map.json, script packages and recording definitions.

/// @param color Three colour channels.
/// @return The JSON array, or NULL on allocation failure; caller owns it.
mano_json_t *mano_model_json_color_to_json(const uint8_t color[3]);

/// @param value Scene to write; must not be NULL.
/// @return The JSON object, or NULL on allocation failure; caller owns it.
mano_json_t *mano_model_json_scene_to_json(const mano_scene_t *value);

/// Reads one stored scene entry strictly; a field of the wrong type fails.
/// @param value JSON entry to read; may be NULL.
/// @param out Receives the scene on success, replacing its contents.
/// @return True when the entry was well formed.
bool mano_model_json_scene_from_json(const mano_json_t *value,
                                     mano_scene_t *out);

/// @param value Music track to write; must not be NULL.
/// @return The JSON object, or NULL on allocation failure; caller owns it.
mano_json_t *mano_model_json_music_to_json(const mano_music_track_t *value);

/// Reads one stored music track strictly; a field of the wrong type fails.
/// @param value JSON entry to read; may be NULL.
/// @param out Receives the track on success, replacing its contents.
/// @return True when the entry was well formed.
bool mano_model_json_music_from_json(const mano_json_t *value,
                                     mano_music_track_t *out);

/// Writes one expression entry under the names character.json gives its fields.
/// @param name Borrowed expression name.
/// @param name_size Byte count of `name`.
/// @param sprite Borrowed sprite path.
/// @param sprite_size Byte count of `sprite`.
/// @param non_humanoid Whether the sprite is a whole picture.
/// @return The JSON object, or NULL on allocation failure; caller owns it.
mano_json_t *mano_model_json_expression_to_json(const char *name,
                                                size_t name_size,
                                                const char *sprite,
                                                size_t sprite_size,
                                                bool non_humanoid);

/// Reads one stored expression entry strictly; a missing `non_humanoid` keeps
/// the character's own framing.
/// @param value JSON entry to read; may be NULL.
/// @param default_non_humanoid Framing to assume when the field is absent.
/// @param out Receives the expression on success, replacing its contents.
/// @return True when the entry was well formed.
bool mano_model_json_expression_from_json(const mano_json_t *value,
                                          bool default_non_humanoid,
                                          mano_expression_t *out);

/// @param value Character to write; must not be NULL.
/// @return The JSON object, or NULL on allocation failure; caller owns it.
mano_json_t *mano_model_json_character_to_json(const mano_character_t *value);

/// Reads the id, name, colour, framing and expressions of a character entry,
/// ignoring the other fields character.json carries, so a recording can read
/// the subset it stores.
/// @param root JSON entry to read; may be NULL.
/// @param out Receives the character on success, replacing its contents.
/// @return True when the entry was well formed.
bool mano_model_json_character_record_from_json(const mano_json_t *root,
                                                mano_character_t *out);

#endif // MANO_GAME_DATA_MODEL_JSON_H
