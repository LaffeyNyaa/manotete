#ifndef MANO_ENGINE_CORE_UTF8_H
#define MANO_ENGINE_CORE_UTF8_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8_codepoint_types.h"

/// @return Byte offset just past the code point at `offset`; a truncated
/// sequence advances by one byte so callers always make progress.
size_t mano_utf8_next(const char *text, size_t size, size_t offset);

/// @return Byte offset of the code point before `offset`, snapping to its lead
/// byte.
size_t mano_utf8_previous(const char *text, size_t size, size_t offset);

/// @return Byte length of the code point starting `text`; one when truncated.
size_t mano_utf8_step(const char *text, size_t size);

/// Decodes the code point at `offset`.
/// @return The code point and its byte length; malformed input yields U+FFFD
/// with length one.
mano_utf8_codepoint_t mano_utf8_decode(const char *text, size_t size,
                                       size_t offset);

/// @return Number of code points in `text`.
size_t mano_utf8_count(const char *text, size_t size);

/// @return Byte offset of code point `index`, clamped to `size`.
size_t mano_utf8_byte_at(const char *text, size_t size, size_t index);

/// @return Number of code points before byte offset `byte`.
size_t mano_utf8_codepoints_before(const char *text, size_t size, size_t byte);

/// @return True for ASCII whitespace (` `, tab, LF, CR, VT, FF).
bool mano_utf8_ascii_space(char character);

/// @return `text` without leading or trailing ASCII whitespace.
void mano_utf8_trim_ascii(const char *text, size_t size, size_t *offset,
                          size_t *length);

/// Copies `text` with terminal-driving controls replaced by `?` and zero-width
/// or bidirectional format code points dropped.
/// @param out Buffer receiving the sanitized bytes plus a NUL terminator.
/// @return OK, or ERR_RANGE when `out` is too small.
mano_status_t mano_utf8_sanitize_display(const char *text, size_t size,
                                         char *out, size_t capacity,
                                         size_t *written);

/// @return `character` folded to ASCII lowercase.
char mano_utf8_ascii_lower(char character);

/// @return The encoded-size, in bytes, of `code` after mapping surrogates and
/// out-of-range values to U+FFFD.
size_t mano_utf8_encoded_size(uint32_t code);

/// Encodes `code` as UTF-8, mapping surrogates and out-of-range values to
/// U+FFFD.
/// @return Number of bytes written (at most four).
size_t mano_utf8_encode(uint32_t code, char out[4]);

/// Copies the first `count` code points of `text` into `out` without splitting
/// one, and terminates the result.
/// @return OK, or ERR_RANGE when `out` cannot hold the prefix.
mano_status_t mano_utf8_prefix(const char *text, size_t size, size_t count,
                               char *out, size_t capacity);

#endif // MANO_ENGINE_CORE_UTF8_H
