#ifndef MANO_ENGINE_CORE_TEXT_H
#define MANO_ENGINE_CORE_TEXT_H

#include <stddef.h>

/// @return The number of bytes before the first NUL, capped at `capacity`; a
/// NULL `text` yields zero.
size_t mano_text_length(const char *text, size_t capacity);

/// Copies `size` bytes at `text` into a fresh NUL-terminated block.
/// @param text Bytes to copy; NULL is allowed only with a zero `size`.
/// @return The block, which the caller frees, or NULL on a NULL `text` with a
/// non-zero `size`, a `size` whose copy would overflow, or allocation failure.
char *mano_text_duplicate(const char *text, size_t size);

#endif // MANO_ENGINE_CORE_TEXT_H
