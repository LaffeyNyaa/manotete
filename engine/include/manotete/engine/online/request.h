#ifndef MANO_ENGINE_ONLINE_REQUEST_H
#define MANO_ENGINE_ONLINE_REQUEST_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/request_types.h"

/// Overall transfer timeout for the non-streaming provider calls: voice
/// enrollment and listing, translation and Fish Audio synthesis. None of them
/// delivers bytes until the provider has produced its whole answer, so only a
/// total timeout bounds a dead endpoint; a streaming speech call cannot use one
/// because it would cut a long utterance short.
#define MANO_REQUEST_TIMEOUT_MS 120000L

/// Caps a provider response so a broken or hostile endpoint cannot exhaust
/// memory in the worker thread that called it. Defined here because both the
/// shared exchange and the voice-customization poster enforce it.
#define MANO_RESPONSE_BODY_LIMIT_BYTES (8U * 1024U * 1024U)

/// @return True for statuses outside the 2xx range every provider accepts.
bool mano_request_status_failed(long status);

/// Builds a JSON POST to `target` carrying the bearer key; `sse` asks DashScope
/// to stream server-sent events. The body is dumped as compact JSON.
/// @param target Provider base URL and path.
/// @param api_key Borrowed bearer key; NULL is allowed only with a zero
/// `api_key_size`.
/// @param body JSON request body; must not be NULL.
/// @param sse True to add the `X-DashScope-SSE: enable` header.
/// @return OK with `request` owned by the caller (release it with
/// `mano_http_request_destroy`), ERR_INVALID for a NULL
/// `body` or a borrowed text that is NULL with a non-zero size, or ERR_ALLOC.
mano_http_request_result_t
mano_request_json_request(mano_provider_target_t target, const char *api_key,
                          size_t api_key_size, const mano_json_t *body,
                          bool sse);

/// Posts `request` with `cancelled` and parses whatever came back, leaving the
/// provider-specific failure payload to the caller.
/// @param http Client to post through.
/// @param request Borrowed request to send.
/// @param cancelled Polled during the transfer; may be NULL.
/// @param user Passed back unchanged to `cancelled`.
/// @return OK with `completed` and `body` filled (`completed` is false and
/// `body` is NULL for a cancelled call, a broken transfer, a body over the
/// limit, a body that is not JSON and a non-2xx status), ERR_INVALID for a NULL
/// argument, ERR_ALLOC when the response body cannot be stored, or ERR_RANGE
/// when the response exceeded
/// `MANO_RESPONSE_BODY_LIMIT_BYTES`. Release `body` with
/// `mano_request_exchange_destroy`.
mano_request_exchange_result_t
mano_request_exchange_json(const mano_http_client_t *http,
                           const mano_http_request_t *request,
                           mano_cancelled_fn_t cancelled, void *user);

/// Releases the parsed body of `exchange` and zeroes it; NULL is a no-op.
void mano_request_exchange_destroy(mano_request_exchange_result_t *exchange);

/// Reports an unexpected failure at warning level, so every provider's boundary
/// picks the same level and key for it.
/// @param message Technical detail of `message_size` bytes, borrowed for the
/// call only; NULL is allowed only with a zero `message_size`.
void mano_request_log_unexpected(const char *message, size_t message_size);

/// Reports an unexpected failure of unknown kind at warning level.
void mano_request_log_unexpected_unknown(void);

#endif // MANO_ENGINE_ONLINE_REQUEST_H
