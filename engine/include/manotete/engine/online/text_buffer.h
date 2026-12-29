#ifndef MANO_ENGINE_ONLINE_TEXT_BUFFER_H
#define MANO_ENGINE_ONLINE_TEXT_BUFFER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"

/// Owned text under construction: a `malloc`ed block that always holds a
/// terminator, so a partial result stays readable as a C string. Build it with
/// the functions below, hand the block out with
/// `mano_online_text_buffer_take`, and release whatever is left with
/// `mano_online_text_buffer_destroy`.
typedef struct mano_online_text_buffer {
    /// Block holding the bytes; NULL while it has none. Always terminated when
    /// non-NULL.
    char *data;

    /// Bytes stored before the terminator.
    size_t count;

    /// Bytes the block can hold, terminator included.
    size_t capacity;
} mano_online_text_buffer_t;

/// Copies `size` bytes at `text` into a new terminated block. Recorded
/// once: every owned text this module hands out is made here, so a caller can
/// always release it with `free`.
/// @param text Bytes to copy; NULL is allowed only with a zero `size`.
/// @return The block, or NULL on a NULL `text` with a non-zero `size`, a `size`
/// whose copy would overflow, or when allocation fails.
char *mano_text_duplicate(const char *text, size_t size);

/// Makes room for `extra` more bytes plus a terminator.
/// @param buffer Buffer to grow; must not be NULL.
/// @return OK, ERR_INVALID for a NULL `buffer`, ERR_RANGE when the total would
/// overflow, or ERR_ALLOC.
mano_status_t mano_online_text_buffer_reserve(mano_online_text_buffer_t *buffer,
                                              size_t extra);

/// Appends `size` bytes at `text` and terminates the result.
/// @param buffer Buffer to extend; must not be NULL.
/// @return OK, ERR_INVALID for a NULL `buffer` or a NULL `text` with a non-zero
/// `size`, ERR_RANGE, or ERR_ALLOC.
mano_status_t mano_online_text_buffer_add(mano_online_text_buffer_t *buffer,
                                          const char *text, size_t size);

/// Appends one character.
/// @return OK, ERR_INVALID for a NULL `buffer`, ERR_RANGE, or ERR_ALLOC.
mano_status_t
mano_online_text_buffer_add_char(mano_online_text_buffer_t *buffer,
                                 char character);

/// Empties the buffer while keeping its block; NULL is a no-op.
void mano_text_buffer_clear(mano_online_text_buffer_t *buffer);

/// Hands the block to the caller and empties the buffer. An empty buffer still
/// yields a terminated block, so only allocation can fail.
/// @return The terminated block, which the caller frees, or NULL on failure or
/// for a NULL `buffer`.
char *mano_online_text_buffer_take(mano_online_text_buffer_t *buffer);

/// Releases the block and zeroes the buffer; NULL is a no-op.
void mano_online_text_buffer_destroy(mano_online_text_buffer_t *buffer);

/// Compares borrowed text against a NUL-terminated literal, the way provider
/// ids, model ids and language codes are matched.
/// @param text Borrowed text to test; NULL matches only the empty literal.
/// @return True when `text` holds exactly the bytes of `literal`.
bool mano_text_equals_literal(const char *text, size_t size,
                              const char *literal);

#endif // MANO_ENGINE_ONLINE_TEXT_BUFFER_H
