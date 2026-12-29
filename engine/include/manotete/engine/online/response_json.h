#ifndef MANO_ENGINE_ONLINE_RESPONSE_JSON_H
#define MANO_ENGINE_ONLINE_RESPONSE_JSON_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/request_types.h"
#include "manotete/engine/online/response_json_types.h"

/// Reports whether a parsed translation response carries a provider failure
/// payload, so the exchange can reject it before the text is read.
typedef bool (*mano_response_failed_fn_t)(const mano_json_t *body, void *user);

/// Posts one JSON translation request with the overall request timeout and
/// returns the parsed response only when the transfer completed with no
/// provider error payload.
/// @param http Client to post through.
/// @param target Provider base URL and path.
/// @param api_key Borrowed bearer key.
/// @param body JSON request body, borrowed for the call.
/// @param cancelled Polled during the transfer; may be NULL.
/// @param failed Reports whether the parsed body is a provider failure; called
/// only once the exchange completed.
/// @param user Passed back unchanged to `cancelled` and `failed`.
/// @return OK with `body` owned by the caller and released with
/// `mano_json_destroy`, ERR_INVALID for a NULL argument,
/// ERR_ALLOC, ERR_RANGE when the response exceeded the body limit, or OK with
/// `body` NULL when the call was cancelled, failed or was rejected as a
/// provider failure.
mano_response_json_result_t mano_response_exchange_translation(
    const mano_http_client_t *http, mano_provider_target_t target,
    const char *api_key, size_t api_key_size, const mano_json_t *body,
    mano_cancelled_fn_t cancelled, mano_response_failed_fn_t failed,
    void *user);

/// Reads translated text from `choices[0].message.content` or `output.text`.
/// @param body Borrowed parsed response; may be NULL.
/// @return OK with `found` and `text` filled (`text` owned when `found` is
/// true), ERR_INVALID for a NULL `body`, or ERR_ALLOC.
mano_response_text_result_t
mano_response_translation_text(const mano_json_t *body);

/// @return True when `choices[0]` reports a provider-blocked finish reason such
/// as TokenHub's `sensitive`; false for a NULL or malformed body.
bool mano_response_choice_blocked(const mano_json_t *body);

#endif // MANO_ENGINE_ONLINE_RESPONSE_JSON_H
