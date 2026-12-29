#include "manotete/engine/online/request.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/http_types.h"
#include "manotete/engine/online/request_types.h"
#include "manotete/engine/online/text_buffer.h"

#include "locales_embedded.h"

bool mano_request_status_failed(long status) {
    return status < 200L || status >= 300L;
}

mano_http_request_result_t
mano_request_json_request(mano_provider_target_t target, const char *api_key,
                          size_t api_key_size, const mano_json_t *body,
                          bool sse) {
    mano_http_request_result_t result = {0};

    if (body == NULL ||
        (target.base_url == NULL && target.base_url_size != 0U) ||
        (target.path == NULL && target.path_size != 0U) ||
        (api_key == NULL && api_key_size != 0U)) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    // The URL, the authorization value and the compact body are assembled into
    // owned blocks before the request takes its own copies of them, so a
    // failure part-way leaves nothing behind.
    mano_online_text_buffer_t url = {0};
    mano_online_text_buffer_t authorization = {0};
    mano_text_result_t body_text = {0};

    mano_status_t status = mano_online_text_buffer_add(&url, target.base_url,
                                                       target.base_url_size);

    if (status == MANO_OK) {
        status =
            mano_online_text_buffer_add(&url, target.path, target.path_size);
    }

    if (status == MANO_OK) {
        body_text = mano_json_dump(body);
        status = body_text.status;
    }

    if (status == MANO_OK) {
        status = mano_online_text_buffer_add(&authorization, "Bearer ", 7U);
    }

    if (status == MANO_OK) {
        status =
            mano_online_text_buffer_add(&authorization, api_key, api_key_size);
    }

    mano_http_request_t request = mano_http_request_default();

    if (status == MANO_OK) {
        status = mano_http_request_set_url(&request, url.data, url.count);
    }

    if (status == MANO_OK) {
        status = mano_http_request_set_body(
            &request, body_text.text,
            body_text.text == NULL ? 0U : strlen(body_text.text));
    }

    if (status == MANO_OK) {
        status = mano_http_request_add_header(&request, "Authorization", 13U,
                                              authorization.data,
                                              authorization.count);
    }

    if (status == MANO_OK) {
        status = mano_http_request_add_header(&request, "Content-Type", 12U,
                                              "application/json", 16U);
    }

    if (status == MANO_OK && sse) {
        status = mano_http_request_add_header(&request, "X-DashScope-SSE", 15U,
                                              "enable", 6U);
    }

    mano_online_text_buffer_destroy(&url);
    mano_online_text_buffer_destroy(&authorization);
    free(body_text.text);

    if (status != MANO_OK) {
        mano_http_request_destroy(&request);
        result.status = status;
        return result;
    }

    result.status = MANO_OK;
    result.request = request;
    return result;
}

typedef struct exchange_context {
    mano_cancelled_fn_t cancelled;
    void *user;
    mano_online_text_buffer_t response;
    bool overflowed;
    bool allocation_failed;
} exchange_context;

static bool exchange_cancelled(void *user) {
    exchange_context *context = user;

    if (context->overflowed || context->allocation_failed) {
        return true;
    }

    return context->cancelled != NULL && context->cancelled(context->user);
}

static void exchange_collect_body(const char *chunk, size_t chunk_size,
                                  void *user) {
    exchange_context *context = user;

    if (context->overflowed || context->allocation_failed) {
        return;
    }

    const size_t size = context->response.count;

    if (chunk_size > MANO_RESPONSE_BODY_LIMIT_BYTES ||
        size > MANO_RESPONSE_BODY_LIMIT_BYTES - chunk_size) {
        context->overflowed = true;
        return;
    }

    if (mano_online_text_buffer_add(&context->response, chunk, chunk_size) !=
        MANO_OK) {
        // The transfer is aborted through the cancellation probe and the
        // caller reports the allocation failure once the transfer returns.
        context->allocation_failed = true;
    }
}

mano_request_exchange_result_t
mano_request_exchange_json(const mano_http_client_t *http,
                           const mano_http_request_t *request,
                           mano_cancelled_fn_t cancelled, void *user) {
    mano_request_exchange_result_t result = {0};

    if (http == NULL || request == NULL) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    exchange_context context = {0};
    context.cancelled = cancelled;
    context.user = user;

    mano_http_result_t transfer = mano_http_client_post(
        http, request, exchange_cancelled, exchange_collect_body, &context);

    if (context.overflowed || context.allocation_failed) {
        mano_http_result_destroy(&transfer);
        mano_online_text_buffer_destroy(&context.response);
        result.status = context.overflowed ? MANO_ERR_RANGE : MANO_ERR_ALLOC;
        return result;
    }

    if (transfer.status != MANO_OK) {
        const mano_status_t status = transfer.status;
        mano_http_result_destroy(&transfer);
        mano_online_text_buffer_destroy(&context.response);
        result.status = status;
        return result;
    }

    if (transfer.cancelled || !transfer.completed ||
        (cancelled != NULL && cancelled(user))) {
        mano_http_result_destroy(&transfer);
        mano_online_text_buffer_destroy(&context.response);
        result.status = MANO_OK;
        return result;
    }

    const char *text =
        context.response.data == NULL ? "" : context.response.data;

    const size_t text_size = context.response.count;

    mano_json_t *body = NULL;

    const mano_status_t status = mano_json_parse(text, text_size, &body);

    const bool failed_status = mano_request_status_failed(transfer.http_status);

    mano_http_result_destroy(&transfer);
    mano_online_text_buffer_destroy(&context.response);

    if (status != MANO_OK || failed_status) {
        mano_json_destroy(body);
        result.status = MANO_OK;
        return result;
    }

    result.status = MANO_OK;
    result.completed = true;
    result.body = body;
    return result;
}

void mano_request_exchange_destroy(mano_request_exchange_result_t *exchange) {
    if (exchange == NULL) {
        return;
    }

    mano_json_destroy(exchange->body);
    exchange->body = NULL;
    exchange->completed = false;
    exchange->status = MANO_OK;
}

void mano_request_log_unexpected(const char *message, size_t message_size) {
    // The catalog template is "Unexpected error: %s", which needs a terminated
    // text; the copy is skipped rather than logging a non-terminated message.
    char *text = mano_text_duplicate(message, message_size);

    if (text == NULL) {
        return;
    }

    mano_log_message_args(MANO_LOG_LEVEL_WARNING,
                          mano_i18n_embedded_key_logUnexpectedError, text);

    free(text);
}

void mano_request_log_unexpected_unknown(void) {
    mano_log_message(MANO_LOG_LEVEL_WARNING,
                     mano_i18n_embedded_key_logUnexpectedErrorUnknown);
}
