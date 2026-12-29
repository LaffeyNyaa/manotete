#ifndef MANO_ENGINE_ONLINE_CHAT_PARSER_H
#define MANO_ENGINE_ONLINE_CHAT_PARSER_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/text_buffer.h"

/// Parses one non-streaming completion response: `choices[0]`'s `finish_reason`
/// and `message` (content, reasoning_content or reasoning, tool calls) plus the
/// usage object.
/// @param body Complete response body text of `body_size` bytes; NULL is
/// allowed only with a zero `body_size`.
/// @return OK with `completion` filled, ERR_INVALID for a NULL `body` with a
/// non-zero size, ERR_ALLOC, or ERR_PARSE for a body that is not a JSON object,
/// a top-level `error` object, missing or empty `choices`, and an answer
/// carrying neither content nor tool calls, so a silent empty turn never goes
/// unnoticed. On failure `error` holds the technical detail, so a caller can
/// report it like the original exception message.
mano_chat_parse_result_t mano_chat_parse(const char *body, size_t body_size);

/// Appends a short sanitized excerpt to `out`: the trimmed body cut at a code
/// point boundary within 512 bytes, prefixed with its byte length; nothing is
/// appended for a blank body.
/// @param body Response body text of `body_size` bytes; NULL is allowed only
/// with a zero `body_size`.
/// @param out Buffer receiving the excerpt; must not be NULL.
/// @return OK, ERR_INVALID for a NULL `out` or a NULL `body` with a non-zero
/// size, or ERR_ALLOC.
mano_status_t mano_chat_excerpt_suffix(const char *body, size_t body_size,
                                       mano_online_text_buffer_t *out);

#endif // MANO_ENGINE_ONLINE_CHAT_PARSER_H
