#ifndef MANO_GAME_DATA_CHARACTER_H
#define MANO_GAME_DATA_CHARACTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/data/model_types.h"

/// Builds an empty character with a humanoid framing, the female gender and no
/// speech language.
/// @param out Receives the character, replacing its contents.
/// @return OK, or ERR_INVALID for a NULL `out`.
mano_status_t mano_character_init(mano_character_t *out);

/// Releases every string `character` owns, destroys its lists and clears it to
/// the empty state.
/// @param character Character to clear; NULL is a no-op.
void mano_character_destroy(mano_character_t *character);

/// Deep-copies `source`.
/// @param source Character to copy; must not be NULL.
/// @param out Receives the copy, replacing its contents.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_ALLOC, which leaves
/// `out` empty.
mano_status_t mano_character_clone(const mano_character_t *source,
                                   mano_character_t *out);

/// Appends an expression and copies both texts.
/// @param character Character to extend; must not be NULL.
/// @param name Borrowed expression name.
/// @param name_size Byte count of `name`.
/// @param sprite Borrowed sprite path, relative to the character folder.
/// @param sprite_size Byte count of `sprite`.
/// @return The appended expression, or NULL for a NULL argument or an
/// allocation failure.
mano_expression_t *mano_character_expression_add(mano_character_t *character,
                                                 const char *name,
                                                 size_t name_size,
                                                 const char *sprite,
                                                 size_t sprite_size);

/// Removes the expression at `index` and releases its texts.
/// @param character Character to shrink; may be NULL.
/// @param index Expression position.
/// @return OK when `index` named an expression.
mano_status_t mano_character_expression_remove(mano_character_t *character,
                                               size_t index);

/// Moves the expression at `from` to `to`; out-of-range or equal indices are
/// ignored.
/// @param character Character to reorder; may be NULL.
/// @param from Expression position to move.
/// @param to Expression position it lands on.
void mano_character_expression_move(mano_character_t *character, size_t from,
                                    size_t to);

/// Appends an empty translation term.
/// @param character Character to extend; may be NULL.
/// @return The appended term, or NULL when `character` is NULL, the
/// `MANO_TERM_CAPACITY` limit is reached, or allocation fails.
mano_story_term_t *mano_character_term_add(mano_character_t *character);

/// Removes the term at `index` and releases its texts.
/// @param character Character to shrink; may be NULL.
/// @param index Term position.
/// @return OK when `index` named a term.
mano_status_t mano_character_term_remove(mano_character_t *character,
                                         size_t index);

/// Appends an empty canned preset.
/// @param character Character to extend; may be NULL.
/// @return The appended preset, or NULL when `character` is NULL, the
/// `MANO_MAX_PRESETS` limit is reached, or allocation fails.
mano_preset_t *mano_character_preset_add(mano_character_t *character);

/// Removes the preset at `index` and releases its texts.
/// @param character Character to shrink; may be NULL.
/// @param index Preset position.
/// @return OK when `index` named a preset.
mano_status_t mano_character_preset_remove(mano_character_t *character,
                                           size_t index);

/// @param character Character to read; may be NULL.
/// @param index Expression position.
/// @return The expression at `index`, or NULL when `index` is out of range.
mano_expression_t *mano_character_expression_at(mano_character_t *character,
                                                size_t index);

/// @param character Character to read; may be NULL.
/// @param index Expression position.
/// @return The expression at `index`, or NULL when `index` is out of range.
const mano_expression_t *
mano_character_expression_const_at(const mano_character_t *character,
                                   size_t index);

/// @param character Character to read; may be NULL.
/// @param index Term position.
/// @return The term at `index`, or NULL when `index` is out of range.
mano_story_term_t *mano_character_term_at(mano_character_t *character,
                                          size_t index);

/// @param character Character to read; may be NULL.
/// @param index Term position.
/// @return The term at `index`, or NULL when `index` is out of range.
const mano_story_term_t *
mano_character_term_const_at(const mano_character_t *character, size_t index);

/// @param character Character to read; may be NULL.
/// @param index Preset position.
/// @return The preset at `index`, or NULL when `index` is out of range.
mano_preset_t *mano_character_preset_at(mano_character_t *character,
                                        size_t index);

/// @param character Character to read; may be NULL.
/// @param index Preset position.
/// @return The preset at `index`, or NULL when `index` is out of range.
const mano_preset_t *
mano_character_preset_const_at(const mano_character_t *character, size_t index);

/// @param character Character to read; may be NULL.
/// @return The expression count, or zero for NULL.
size_t mano_character_expression_count(const mano_character_t *character);

/// @param character Character to read; may be NULL.
/// @return The term count, or zero for NULL.
size_t mano_character_term_count(const mano_character_t *character);

/// @param character Character to read; may be NULL.
/// @return The preset count, or zero for NULL.
size_t mano_character_preset_count(const mano_character_t *character);

#endif // MANO_GAME_DATA_CHARACTER_H
