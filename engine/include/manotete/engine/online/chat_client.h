#ifndef MANO_ENGINE_ONLINE_CHAT_CLIENT_H
#define MANO_ENGINE_ONLINE_CHAT_CLIENT_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/http.h"

/// Result of one chat completion: on OK `completion` is filled and `error` is
/// NULL; on failure `completion` is zeroed and `error` holds the technical
/// detail (the refusal status with a short body excerpt, a transport failure,
/// a missing API key or a parse failure), or NULL when nothing was recorded.
/// Release it with `mano_chat_parse_result_destroy`.
typedef mano_chat_parse_result_t mano_chat_complete_result_t;

/// Client for the OpenAI-compatible chat-completion providers the computer
/// players talk to. The handle is opaque and owns its HTTP transport; it is
/// not shared between threads.
typedef struct mano_chat_client mano_chat_client_t;

/// Creates a client.
/// @return The new handle, or NULL when it cannot be allocated.
mano_chat_client_t *mano_chat_client_create(void);

/// Releases `client`; NULL is a no-op.
void mano_chat_client_destroy(mano_chat_client_t *client);

/// Runs one non-streaming chat completion to the end and returns the parsed
/// result. `cancelled` is polled during the call and aborts it; `user` is
/// passed back unchanged to it.
/// @param client Client to post through.
/// @param options Call configuration; must not be NULL.
/// @param messages Borrowed messages; NULL with a zero count is allowed.
/// @param message_count Number of messages.
/// @param tools Borrowed tools; NULL with a zero count is allowed.
/// @param tool_count Number of tools.
/// @param cancelled Cancellation probe; may be NULL.
/// @param user Context passed back unchanged to `cancelled`.
/// @return OK with `completion` filled, ERR_INVALID for a NULL client,
/// options or borrowed `data` or a provider id the client does not know,
/// ERR_NOT_FOUND when no API key is configured for the provider, ERR_STATE
/// when the call was cancelled, ERR_RANGE when the response exceeded the body
/// limit, ERR_IO when the transport failed, ERR_ALLOC, or ERR_PARSE when the
/// provider refused the request or the body did not parse. `error` holds the
/// detail on every failure once allocation succeeds.
mano_chat_complete_result_t mano_chat_client_complete(
    const mano_chat_client_t *client, const mano_chat_options_t *options,
    const mano_chat_message_t *messages, size_t message_count,
    const mano_chat_tool_t *tools, size_t tool_count,
    mano_cancelled_fn_t cancelled, void *user);

#endif // MANO_ENGINE_ONLINE_CHAT_CLIENT_H
