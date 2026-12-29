#ifndef MANO_ENGINE_ONLINE_BASE64_H
#define MANO_ENGINE_ONLINE_BASE64_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// Encodes bytes into the base64 alphabet with padding and no line breaks.
/// @param data Bytes to encode; NULL is allowed only with a zero `size`.
/// @return OK and the encoded text, which the caller frees; ERR_INVALID for a
/// NULL `data` with a non-zero `size`, or ERR_ALLOC.
mano_text_result_t mano_online_base64_encode(const uint8_t *data, size_t size);

/// Decodes base64 text, tolerating line breaks and spaces; any other character
/// outside the standard alphabet fails the call. A `=` ends the data, URL-safe
/// characters are rejected, and a lone trailing character has no complete byte
/// and is dropped.
/// @param text Base64 text of `size` bytes; NULL is allowed only with a zero
/// `size`.
/// @return OK and the decoded bytes, which the caller frees; ERR_INVALID for a
/// NULL `text` with a non-zero `size`, ERR_PARSE for an invalid character, or
/// ERR_ALLOC.
mano_bytes_result_t mano_online_base64_decode(const char *text, size_t size);

#endif // MANO_ENGINE_ONLINE_BASE64_H
