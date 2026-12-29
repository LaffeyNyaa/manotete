#ifndef MANO_ENGINE_ONLINE_HTTP_TYPES_H
#define MANO_ENGINE_ONLINE_HTTP_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"

/// Connect timeout a request carries until it is changed.
#define MANO_HTTP_DEFAULT_CONNECT_TIMEOUT_MS 10000L

/// Stall watchdog window a request carries until it is changed.
#define MANO_HTTP_DEFAULT_STALL_TIMEOUT_SECONDS 60L

/// One request header name/value pair. Both texts are owned by the request that
/// holds the pair and are released when that request is destroyed.
typedef struct mano_http_header {
    char *name;
    char *value;
} mano_http_header_t;

/// One blocking HTTPS POST request. The URL, the body and every header are
/// owned by the struct: build one with
/// `mano_http_request_default` and the setters, and release
/// it with `mano_http_request_destroy`.
typedef struct mano_http_request {
    /// Request URL; NULL until set and treated as empty.
    char *url;

    /// Run of `header_count` headers; NULL when there are none.
    mano_http_header_t *headers;

    size_t header_count;

    /// Request body; NULL is treated as an empty body.
    char *body;

    /// Connection timeout in milliseconds.
    long connect_timeout_ms;

    /// Low-speed watchdog window in seconds: the transfer aborts when its
    /// throughput stays under 100 bytes per second for this long. Zero disables
    /// the watchdog, which a non-streaming call needs because it receives no
    /// bytes until the whole message is generated.
    long stall_timeout_seconds;

    /// Overall transfer timeout in milliseconds; zero means no total timeout,
    /// so a caller that expects no bytes for a long time can still bound a dead
    /// provider.
    long timeout_ms;
} mano_http_request_t;

/// Headers known before any response body is delivered. `content_type` is
/// borrowed from the transport and stays valid only for the callback that
/// receives the response.
typedef struct mano_http_response {
    long status;
    const char *content_type;
    size_t content_type_size;
} mano_http_response_t;

/// Outcome of one transfer. `status` is OK whenever a transfer outcome was
/// produced, ERR_INVALID for a NULL argument, or ERR_ALLOC when the error text
/// could not be stored. `completed` is true only when libcurl finished the
/// transfer; `cancelled` is true when the cancellation probe aborted it;
/// `http_status` is the HTTP response code when `completed` holds and zero
/// otherwise; `error` is owned and NULL when no error text applies. Release the
/// error with `mano_http_result_destroy`.
typedef struct mano_http_result {
    mano_status_t status;
    bool completed;
    bool cancelled;
    long http_status;
    char *error;
} mano_http_result_t;

/// Result of building a request: `request` is owned by the caller on OK and
/// zeroed otherwise. Release it with
/// `mano_http_request_destroy`.
typedef struct mano_http_request_result {
    mano_status_t status;
    mano_http_request_t request;
} mano_http_request_result_t;

#endif // MANO_ENGINE_ONLINE_HTTP_TYPES_H
