#ifndef MANO_ENGINE_CORE_BASE64_H
#define MANO_ENGINE_CORE_BASE64_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// Encodes `size` bytes at `data` as standard padded base64.
/// @param out Buffer receiving the result plus a NUL terminator.
/// @param capacity Bytes available in `out`; must cover the encoded form.
/// @param written Receives the number of characters written, excluding the
/// terminator.
/// @return OK, or ERR_RANGE when `out` is too small.
mano_status_t mano_base64_encode(const unsigned char *data, size_t size,
                                 char *out, size_t capacity, size_t *written);

/// @return Encoded length of `size` bytes.
size_t mano_base64_encoded_size(size_t size);

/// Decodes standard or URL-safe base64; padding is optional and whitespace is
/// ignored.
/// @param out Buffer receiving the decoded bytes.
/// @return OK, or ERR_PARSE on invalid input or ERR_RANGE when `out` is small.
mano_status_t mano_base64_decode(const char *text, size_t size,
                                 unsigned char *out, size_t capacity,
                                 size_t *written);

#endif // MANO_ENGINE_CORE_BASE64_H
