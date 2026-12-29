#ifndef MANO_GAME_DATA_MODEL_COMMON_H
#define MANO_GAME_DATA_MODEL_COMMON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/data/model_types.h"

/// @param language Speech synthesis language.
/// @return The NUL-terminated speech synthesis code of `language`, e.g. `zh`,
/// borrowed from a static table; the original language and an out-of-range
/// value carry an empty code.
const char *mano_tts_code(mano_tts_language_t language);

/// @param language Speech synthesis language.
/// @return The NUL-terminated English language name translation backends
/// expect, borrowed from a static table; NULL for the original language and
/// for an out-of-range value.
const char *mano_tts_name(mano_tts_language_t language);

/// @param language Speech synthesis language.
/// @return The localized display label of `language`, borrowed from the
/// process-wide locale; NULL for an out-of-range value or when the locale is
/// unavailable.
const char *mano_tts_label(mano_tts_language_t language);

/// Writes the storey name for a vertical position, e.g. `1F` or `B2F`.
/// @param y Vertical position in metres.
/// @return OK and the label, which the caller frees; ERR_ALLOC or ERR_RANGE.
mano_text_result_t mano_floor_label(float y);

/// Assembles a decimal fixed-point text of the spec's value with exactly its
/// fraction digits from scaled integers, rounding ties to even like the
/// `{:.Nf}` format presentation.
/// @param spec Value and fraction-digit count to render.
/// @return OK and the text, which the caller frees; ERR_ALLOC or ERR_RANGE.
mano_text_result_t mano_fixed_text(mano_fixed_text_spec_t spec);

/// Trims ASCII whitespace from both ends of `name`.
/// @param name Borrowed text to trim.
/// @param size Byte count of `name`.
/// @return OK and the trimmed text, which the caller frees; ERR_INVALID for a
/// NULL `name` with a non-zero `size`, or ERR_ALLOC.
mano_text_result_t mano_name_trim(const char *name, size_t size);

/// Folds a name for uniqueness comparison: trimmed, with ASCII letters
/// lowercased.
/// @param name Borrowed text to fold.
/// @param size Byte count of `name`.
/// @return OK and the folded text, which the caller frees; ERR_INVALID for a
/// NULL `name` with a non-zero `size`, or ERR_ALLOC.
mano_text_result_t mano_name_folded(const char *name, size_t size);

/// Deep-copies one id pair.
/// @param source Pair to copy; NULL members read as empty.
/// @param out Receives the copy; overwritten on success only.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_ALLOC.
mano_status_t mano_id_pair_clone(const mano_id_pair_t *source,
                                 mano_id_pair_t *out);

/// Releases the strings one id pair owns; NULL is a no-op.
/// @param pair Pair to clear.
void mano_id_pair_destroy(mano_id_pair_t *pair);

#endif // MANO_GAME_DATA_MODEL_COMMON_H
