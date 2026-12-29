#ifndef MANO_GAME_EDITOR_EDITOR_H
#define MANO_GAME_EDITOR_EDITOR_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/editor/editor_types.h"

typedef struct mano_character mano_character_t;

/// Parses a whole decimal number with no trailing text, rejecting values that
/// overflow or are not finite, so a scene coordinate never saves `inf`.
/// @param text Borrowed text to parse.
/// @param text_size Byte count of `text`.
/// @param out Receives the parsed value on success.
/// @return True when the whole text was one finite decimal number.
bool mano_editor_parse_finite_float(const char *text, size_t text_size,
                                    float *out);

/// Parses a whole decimal integer in `0~255`, the range a theme color channel
/// stores; anything else is rejected instead of silently becoming zero.
/// @param text Borrowed text to parse.
/// @param text_size Byte count of `text`.
/// @param out Receives the parsed channel on success.
/// @return True when the whole text was one decimal channel value.
bool mano_editor_parse_channel_value(const char *text, size_t text_size,
                                     int *out);

/// @param character Character to search; must not be NULL.
/// @param name Borrowed preset name.
/// @param name_size Byte count of `name`.
/// @param out Receives the preset index on success.
/// @return True when an exact name matched.
bool mano_editor_preset_index_by_name(const mano_character_t *character,
                                      const char *name, size_t name_size,
                                      size_t *out);

/// Finds an unused file path in `directory` with the given prefix and
/// extension.
/// @param directory Borrowed directory path.
/// @param directory_size Byte count of `directory`.
/// @param parts Prefix and extension of the generated name.
/// @return OK and the owned path; empty text when no name came free.
mano_text_result_t mano_editor_unique_file(const char *directory,
                                           size_t directory_size,
                                           const mano_file_name_parts_t *parts);

/// Builds the relative asset path for an imported file.
/// @param category Borrowed category folder, e.g. `characters`.
/// @param category_size Byte count of `category`.
/// @param id Borrowed entity id.
/// @param id_size Byte count of `id`.
/// @param absolute Borrowed absolute or generic file path.
/// @param absolute_size Byte count of `absolute`.
/// @return OK and the owned relative path.
mano_text_result_t mano_editor_relative_path(const char *category,
                                             size_t category_size,
                                             const char *id, size_t id_size,
                                             const char *absolute,
                                             size_t absolute_size);

/// Short random id used as the stored stem of an imported music file.
/// @return OK and the owned 16-character hex id.
mano_text_result_t mano_editor_random_music_id(void);

/// Initializes an empty import job.
/// @param job Job to initialize; must not be NULL.
void mano_import_job_init(mano_import_job_t *job);

/// Releases every owned text of `job`; NULL is a no-op.
void mano_import_job_destroy(mano_import_job_t *job);

/// Carries out the conversion a job asked for on a worker thread and records
/// its outcome in `ok` and `failure`; `finished` is set by the caller once
/// this returns.
/// @param job In-flight job.
void mano_import_job_run(mano_import_job_t *job);

#endif // MANO_GAME_EDITOR_EDITOR_H
