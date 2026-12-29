#ifndef MANO_ENGINE_ONLINE_REQUEST_TYPES_H
#define MANO_ENGINE_ONLINE_REQUEST_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"

/// Where a provider call goes: a path joined onto the provider's own base. The
/// two halves are plain text that used to sit next to each other in every
/// request builder, where one swap posts a bearer key to another site, so they
/// travel as one named value instead. Both texts are borrowed.
typedef struct mano_provider_target {
    const char *base_url;
    size_t base_url_size;
    const char *path;
    size_t path_size;
} mano_provider_target_t;

/// One JSON POST and its parsed body. `status` is OK whenever the exchange ran
/// to a decision, ERR_INVALID for a NULL argument, ERR_ALLOC, or ERR_RANGE when
/// the response exceeded the body limit. `completed` is false for a cancelled
/// call, a broken transfer, a body that is not JSON and a non-2xx status, so a
/// provider's own failure payload is checked only once `completed` holds:
/// DashScope signals it with a top-level `code`, TokenHub with `error`. `body`
/// is owned when non-NULL and released with
/// `mano_request_exchange_destroy`.
typedef struct mano_request_exchange_result {
    mano_status_t status;
    bool completed;
    mano_json_t *body;
} mano_request_exchange_result_t;

#endif // MANO_ENGINE_ONLINE_REQUEST_TYPES_H
