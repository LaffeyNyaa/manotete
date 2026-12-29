#ifndef MANO_ENGINE_ONLINE_CHAT_H
#define MANO_ENGINE_ONLINE_CHAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/online/chat_types.h"

/// @return An options value with `thinking` enabled and no budget; the caller
/// sets the borrowed texts before using it.
mano_chat_options_t mano_chat_options_default(void);

/// Fills `call` with owned copies of the three texts; a NULL text reads as
/// empty when its size is zero.
/// @param call Receives the call, replacing its contents.
/// @return OK, ERR_INVALID for a NULL `call` or a text that is NULL with a
/// non-zero size, or ERR_ALLOC. On failure `call` stays zeroed.
mano_status_t mano_chat_tool_call_init(mano_chat_tool_call_t *call,
                                       const char *id, size_t id_size,
                                       const char *name, size_t name_size,
                                       const char *arguments,
                                       size_t arguments_size);

/// Releases the three texts of `call` and zeroes it; NULL is a no-op.
void mano_chat_tool_call_destroy(mano_chat_tool_call_t *call);

/// Releases every call of `list` and then the run itself, zeroing the list;
/// NULL is a no-op.
void mano_chat_tool_call_list_destroy(mano_chat_tool_call_list_t *list);

/// Releases the texts and tool calls of `completion` and zeroes it; NULL is a
/// no-op.
void mano_chat_completion_destroy(mano_chat_completion_t *completion);

/// Releases `result` and everything it owns, then zeroes it; NULL is a no-op.
void mano_chat_parse_result_destroy(mano_chat_parse_result_t *result);

/// Builds the non-streaming JSON request body: the model, messages, the
/// explicit thinking flags, and the tools as OpenAI function tool objects whose
/// parameters come from parsing `parameters_json` (an unparsable schema becomes
/// an empty object). `stream` and `stream_options` stay absent because a
/// provider rejects a `stream_options` object once `stream` is false.
/// @param options Call configuration; must not be NULL.
/// @param messages Borrowed array of `message_count` messages; NULL with a zero
/// count is allowed.
/// @param tools Borrowed array of `tool_count` tools; NULL with a zero count is
/// allowed.
/// @return OK and the compact JSON text, which the caller frees; ERR_INVALID
/// for a NULL argument or a borrowed text that is NULL with a non-zero size, or
/// ERR_ALLOC.
mano_text_result_t mano_chat_request_body(const mano_chat_options_t *options,
                                          const mano_chat_message_t *messages,
                                          size_t message_count,
                                          const mano_chat_tool_t *tools,
                                          size_t tool_count);

#endif // MANO_ENGINE_ONLINE_CHAT_H
