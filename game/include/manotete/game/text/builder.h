#ifndef MANO_GAME_TEXT_BUILDER_H
#define MANO_GAME_TEXT_BUILDER_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// A growable byte block whose contents always stay NUL-terminated, the shape a
/// game module assembles text of unknown length with. The builder owns `data`
/// until `finish` hands it to the caller or `release` frees it.
typedef struct mano_text_builder {
    char *data;
    size_t size;
    size_t capacity;
} mano_text_builder_t;

/// Starts an empty builder with no block allocated.
/// @param builder Builder to initialise; must not be NULL.
void mano_text_builder_init(mano_text_builder_t *builder);

/// Frees the block the builder owns and returns it to the empty state; NULL is
/// a no-op.
void mano_text_builder_release(mano_text_builder_t *builder);

/// Empties the builder while keeping its block for reuse.
/// @param builder Builder to empty; NULL is a no-op.
void mano_text_builder_clear(mano_text_builder_t *builder);

/// Appends `size` bytes at `text`.
/// @param builder Builder to extend; must not be NULL.
/// @param text Borrowed bytes to append.
/// @param size Byte count of `text`.
/// @return OK, ERR_INVALID for a NULL `text` with a non-zero size, or
/// ERR_ALLOC when the block cannot grow; the builder keeps what it held.
mano_status_t mano_text_builder_append(mano_text_builder_t *builder,
                                       const char *text, size_t size);

/// Appends the NUL-terminated `text`, which may be NULL for nothing.
/// @param builder Builder to extend; must not be NULL.
/// @param text Borrowed text to append.
/// @return OK, or ERR_ALLOC.
mano_status_t mano_text_builder_append_cstr(mano_text_builder_t *builder,
                                            const char *text);

/// Appends one byte.
/// @param builder Builder to extend; must not be NULL.
/// @param character Byte to append.
/// @return OK, or ERR_ALLOC.
mano_status_t mano_text_builder_push(mano_text_builder_t *builder,
                                     char character);

/// Drops the last byte.
/// @param builder Builder to shorten; NULL or empty is a no-op.
void mano_text_builder_pop(mano_text_builder_t *builder);

/// @param builder Builder to read; NULL reads as empty.
/// @return The bytes written so far, which may be NULL while nothing was.
const char *mano_text_builder_text(const mano_text_builder_t *builder);

/// @param builder Builder to read; NULL reads as empty.
/// @return The byte count written so far.
size_t mano_text_builder_size(const mano_text_builder_t *builder);

/// Hands the finished text to the caller and returns the builder to the empty
/// state. The caller frees the text with `free`.
/// @param builder Builder to finish; must not be NULL.
/// @return OK and the NUL-terminated text, which is never NULL, or ERR_ALLOC
/// when even the empty text cannot be allocated.
mano_text_result_t mano_text_builder_finish(mano_text_builder_t *builder);

#endif // MANO_GAME_TEXT_BUILDER_H
