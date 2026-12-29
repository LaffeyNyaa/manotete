#ifndef MANO_ENGINE_ONLINE_RESPONSE_JSON_TYPES_H
#define MANO_ENGINE_ONLINE_RESPONSE_JSON_TYPES_H

#include <stdbool.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"

/// Result of one accepted translation response: `body` is the parsed response,
/// owned by the caller and released with `mano_json_destroy`;
/// it is NULL when the call was cancelled, failed or was rejected as a provider
/// failure.
typedef struct mano_response_json_result {
    mano_status_t status;
    mano_json_t *body;
} mano_response_json_result_t;

/// Result of reading translated text out of a response: `text` is owned and
/// non-NULL when `found` is true; it is NULL when `found` is false or `status`
/// is not OK. Release it with `free`.
typedef struct mano_response_text_result {
    mano_status_t status;
    bool found;
    char *text;
} mano_response_text_result_t;

#endif // MANO_ENGINE_ONLINE_RESPONSE_JSON_TYPES_H
