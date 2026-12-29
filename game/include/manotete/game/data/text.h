#ifndef MANO_GAME_DATA_TEXT_H
#define MANO_GAME_DATA_TEXT_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"

/// Owned text members of the data model are NUL-terminated blocks the member
/// owns, NULL for the empty text. These helpers keep that invariant at one
/// place and mirror the operations the model needs on one member.

/// @param text Owned text, or NULL for the empty text.
/// @return True when `text` is NULL or holds no byte.
bool mano_text_is_empty(const char *text);

/// @param text Owned text, or NULL for the empty text.
/// @param other Borrowed text to compare with.
/// @param other_size Byte count of `other`.
/// @return True when both hold the same bytes.
bool mano_text_equals(const char *text, const char *other, size_t other_size);

/// @param left Owned text, or NULL for the empty text.
/// @param right Owned text, or NULL for the empty text.
/// @return True when both hold the same bytes.
bool mano_text_same(const char *left, const char *right);

/// Copies `size` bytes at `text` into a fresh owned block.
/// @param text Borrowed text to copy.
/// @param size Byte count of `text`.
/// @param out Receives the copy, or NULL when the text is empty; untouched on
/// failure.
/// @return OK, ERR_INVALID for a NULL `out` or a NULL `text` with a non-zero
/// size, or ERR_ALLOC.
mano_status_t mano_text_copy(const char *text, size_t size, char **out);

/// Replaces the owned block at `text` with a copy of `size` bytes at `value`.
/// @param text Borrowed address of an owned block; the old value is released.
/// @param value Borrowed text to store.
/// @param size Byte count of `value`; zero stores NULL.
/// @return OK, ERR_INVALID or ERR_ALLOC, which leaves the old value in place.
mano_status_t mano_text_assign(char **text, const char *value, size_t size);

/// Deep-copies an owned block.
/// @param source Owned text, or NULL for the empty text.
/// @param out Receives the copy; NULL when `source` is NULL or empty; untouched
/// on failure.
/// @return OK, ERR_INVALID for a NULL `out`, or ERR_ALLOC.
mano_status_t mano_text_clone(const char *source, char **out);

/// Releases the owned block at `text` and stores NULL; NULL is a no-op.
/// @param text Borrowed address of an owned block.
void mano_text_release(char **text);

/// Appends `size` bytes at `value` to the owned block at `text`, creating it
/// when NULL.
/// @param text Borrowed address of an owned block.
/// @param value Borrowed text to append.
/// @param size Byte count of `value`.
/// @return OK, ERR_INVALID or ERR_ALLOC, which leaves the old value in place.
mano_status_t mano_text_append(char **text, const char *value, size_t size);

/// Keeps only the first `size` bytes of `text`, clamped to its length.
/// @param text Owned text, NUL-terminated; NULL is a no-op.
/// @param size New byte length.
/// @return OK, or ERR_INVALID for a NULL `text` with a non-zero `size`.
mano_status_t mano_text_resize(char *text, size_t size);

#endif // MANO_GAME_DATA_TEXT_H
