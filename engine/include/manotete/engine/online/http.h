#ifndef MANO_ENGINE_ONLINE_HTTP_H
#define MANO_ENGINE_ONLINE_HTTP_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/online/http_types.h"

/// Polled while a transfer runs; returning true aborts it with `cancelled` set.
/// `user` is the context passed to the transfer unchanged.
typedef bool (*mano_cancelled_fn_t)(void *user);

/// Receives every response body chunk as it arrives. `chunk` is borrowed and
/// stays valid only for the call. `user` is the context passed to the transfer
/// unchanged.
typedef void (*mano_bytes_fn_t)(const char *chunk, size_t chunk_size,
                                void *user);

/// Receives the response status and content type once the response headers are
/// known, before any body bytes. `response` is borrowed and stays valid only
/// for the call. `user` is the context passed to the transfer unchanged.
typedef void (*mano_response_fn_t)(const mano_http_response_t *response,
                                   void *user);

/// @return A request with no URL, headers or body, and the default timeouts.
mano_http_request_t mano_http_request_default(void);

/// Releases everything `request` owns and zeroes it; NULL is a no-op.
void mano_http_request_destroy(mano_http_request_t *request);

/// Replaces the request URL with a copy of `url`.
/// @param request Request to update; must not be NULL.
/// @param url Borrowed URL text; NULL is allowed only with a zero `size`.
/// @return OK, ERR_INVALID for a NULL request or a NULL `url` with a non-zero
/// `size`, or ERR_ALLOC.
mano_status_t mano_http_request_set_url(mano_http_request_t *request,
                                        const char *url, size_t size);

/// Replaces the request body with a copy of `body`.
/// @param request Request to update; must not be NULL.
/// @param body Borrowed body text; NULL is allowed only with a zero `size`.
/// @return OK, ERR_INVALID for a NULL request or a NULL `body` with a non-zero
/// `size`, or ERR_ALLOC.
mano_status_t mano_http_request_set_body(mano_http_request_t *request,
                                         const char *body, size_t size);

/// Appends one header pair, copying both texts.
/// @param request Request to update; must not be NULL.
/// @param name Borrowed header name; NULL is allowed only with a zero `size`.
/// @param value Borrowed header value; NULL is allowed only with a zero `size`.
/// @return OK, ERR_INVALID for a NULL request or a text that is NULL with a
/// non-zero size, ERR_RANGE when the header count cannot grow, or ERR_ALLOC.
mano_status_t mano_http_request_add_header(mano_http_request_t *request,
                                           const char *name, size_t name_size,
                                           const char *value,
                                           size_t value_size);

/// Releases the error text of `result` and zeroes the struct; NULL is a no-op.
void mano_http_result_destroy(mano_http_result_t *result);

/// Synchronous HTTPS POST client; response bytes arrive through callbacks. The
/// handle is opaque and owns the outcome of the process-wide curl
/// initialization, so a failed init never reaches an uninitialized transfer.
typedef struct mano_http_client mano_http_client_t;

/// Creates a client.
/// @return The new handle, or NULL when it cannot be allocated.
mano_http_client_t *mano_http_client_create(void);

/// Releases `client`; NULL is a no-op.
void mano_http_client_destroy(mano_http_client_t *client);

/// Sends `request` and streams every response chunk into `on_bytes`; a NULL
/// `cancelled` never cancels and a NULL `on_bytes` discards the body. `user` is
/// passed back unchanged to both callbacks.
/// @param client Client to post through.
/// @param request Borrowed request to send.
/// @param cancelled Cancellation probe; may be NULL.
/// @param on_bytes Body chunk receiver; may be NULL.
/// @param user Context passed back unchanged to the callbacks.
/// @return The transfer outcome; `status` is OK with the fields below filled,
/// ERR_INVALID for a NULL client or request, or ERR_ALLOC when the error text
/// cannot be stored. A failed curl initialization or handle creation is
/// reported through `error` with `completed` false, not through `status`.
mano_http_result_t mano_http_client_post(const mano_http_client_t *client,
                                         const mano_http_request_t *request,
                                         mano_cancelled_fn_t cancelled,
                                         mano_bytes_fn_t on_bytes, void *user);

/// Like `post`, and also reports the response status and content type to
/// `on_response` before the first body byte, so binary consumers can reject
/// error bodies before interpreting them as audio; NULL skips the report.
/// @return The transfer outcome, with the same contract as `post`.
mano_http_result_t mano_http_client_send(const mano_http_client_t *client,
                                         const mano_http_request_t *request,
                                         mano_cancelled_fn_t cancelled,
                                         mano_bytes_fn_t on_bytes,
                                         mano_response_fn_t on_response,
                                         void *user);

#endif // MANO_ENGINE_ONLINE_HTTP_H
