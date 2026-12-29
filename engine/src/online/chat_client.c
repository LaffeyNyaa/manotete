#include "manotete/engine/online/chat_client.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_parser.h"
#include "manotete/engine/online/chat_types.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/http_types.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/request.h"
#include "manotete/engine/online/text_buffer.h"

#define DASHSCOPE_CHAT_URL                                                     \
    "https://maas.qianwenaiapi.com/compatible-mode/v1/chat/completions"
#define TOKENHUB_CHAT_URL "https://tokenhub.tencentmaas.com/v1/chat/completions"
#define DEEPSEEK_CHAT_URL "https://api.deepseek.com/chat/completions"

// Overall timeout of one non-streaming chat completion, which receives no
// bytes until the model has generated its whole answer.
static const long CHAT_TIMEOUT_MS = 600000L;

// Cap on the response body a chat provider may return in one call.
static const size_t CHAT_BODY_LIMIT_BYTES = (size_t)8U * 1024U * 1024U;

struct mano_chat_client {
    mano_http_client_t *http;
};

static const char *chat_endpoint(const char *provider, size_t provider_size) {
    if (mano_text_equals_literal(provider, provider_size,
                                 MANO_DASHSCOPE_PROVIDER_ID)) {
        return DASHSCOPE_CHAT_URL;
    }

    if (mano_text_equals_literal(provider, provider_size,
                                 MANO_TOKENHUB_PROVIDER_ID)) {
        return TOKENHUB_CHAT_URL;
    }

    if (mano_text_equals_literal(provider, provider_size,
                                 MANO_DEEPSEEK_PROVIDER_ID)) {
        return DEEPSEEK_CHAT_URL;
    }

    return NULL;
}

static mano_chat_complete_result_t fail_with(mano_status_t status,
                                             char *error) {
    mano_chat_complete_result_t result = {0};

    if (error == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    result.status = status;
    result.error = error;
    return result;
}

static char *make_error(const char *prefix) {
    return mano_text_duplicate(prefix, strlen(prefix));
}

static char *make_error_with_text(const char *prefix, const char *tail,
                                  size_t tail_size) {
    mano_online_text_buffer_t error = {0};

    mano_status_t status =
        mano_online_text_buffer_add(&error, prefix, strlen(prefix));

    if (status == MANO_OK) {
        status = mano_online_text_buffer_add(&error, tail, tail_size);
    }

    if (status != MANO_OK) {
        mano_online_text_buffer_destroy(&error);
        return NULL;
    }

    return mano_online_text_buffer_take(&error);
}

static char *make_refusal_error(long status, const char *body,
                                size_t body_size) {
    char prefix[64];

    const int length = snprintf(prefix, sizeof(prefix),
                                "Chat completion failed (HTTP %ld)", status);

    if (length < 0 || (size_t)length >= sizeof(prefix)) {
        return NULL;
    }

    mano_online_text_buffer_t error = {0};

    mano_status_t result =
        mano_online_text_buffer_add(&error, prefix, (size_t)length);

    if (result == MANO_OK) {
        result = mano_chat_excerpt_suffix(body, body_size, &error);
    }

    if (result != MANO_OK) {
        mano_online_text_buffer_destroy(&error);
        return NULL;
    }

    return mano_online_text_buffer_take(&error);
}

typedef struct chat_collect_context {
    mano_cancelled_fn_t cancelled;
    void *user;
    mano_online_text_buffer_t body;
    bool overflowed;
    bool allocation_failed;
} chat_collect_context;

static bool chat_collect_cancelled(void *user) {
    chat_collect_context *context = user;

    if (context->overflowed || context->allocation_failed) {
        return true;
    }

    return context->cancelled != NULL && context->cancelled(context->user);
}

static void chat_collect_body(const char *chunk, size_t chunk_size,
                              void *user) {
    chat_collect_context *context = user;

    if (context->overflowed || context->allocation_failed) {
        return;
    }

    const size_t size = context->body.count;

    if (chunk_size > CHAT_BODY_LIMIT_BYTES ||
        size > CHAT_BODY_LIMIT_BYTES - chunk_size) {
        context->overflowed = true;
        return;
    }

    if (mano_online_text_buffer_add(&context->body, chunk, chunk_size) !=
        MANO_OK) {
        context->allocation_failed = true;
    }
}

mano_chat_client_t *mano_chat_client_create(void) {
    mano_chat_client_t *client = calloc(1U, sizeof(mano_chat_client_t));

    if (client == NULL) {
        return NULL;
    }

    client->http = mano_http_client_create();

    if (client->http == NULL) {
        free(client);
        return NULL;
    }

    return client;
}

void mano_chat_client_destroy(mano_chat_client_t *client) {
    if (client == NULL) {
        return;
    }

    mano_http_client_destroy(client->http);
    free(client);
}

mano_chat_complete_result_t mano_chat_client_complete(
    const mano_chat_client_t *client, const mano_chat_options_t *options,
    const mano_chat_message_t *messages, size_t message_count,
    const mano_chat_tool_t *tools, size_t tool_count,
    mano_cancelled_fn_t cancelled, void *user) {
    mano_chat_complete_result_t result = {0};

    if (client == NULL || options == NULL ||
        (options->provider == NULL && options->provider_size != 0U) ||
        (options->model == NULL && options->model_size != 0U) ||
        (options->api_key == NULL && options->api_key_size != 0U) ||
        (messages == NULL && message_count != 0U) ||
        (tools == NULL && tool_count != 0U)) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    const char *endpoint =
        chat_endpoint(options->provider, options->provider_size);

    if (endpoint == NULL) {
        return fail_with(
            MANO_ERR_INVALID,
            make_error_with_text("Unknown chat provider: ", options->provider,
                                 options->provider_size));
    }

    const mano_api_key_source_t source = {
        options->provider, options->provider_size, options->api_key,
        options->api_key_size};

    mano_text_result_t key = mano_resolve_api_key(source);

    if (key.status != MANO_OK) {
        free(key.text);

        return fail_with(key.status,
                         make_error("Failed to resolve the chat API key"));
    }

    if (key.text == NULL || key.text[0] == '\0') {
        free(key.text);

        return fail_with(MANO_ERR_NOT_FOUND,
                         make_error_with_text("No API key for chat provider ",
                                              options->provider,
                                              options->provider_size));
    }

    mano_text_result_t built = mano_chat_request_body(
        options, messages, message_count, tools, tool_count);

    if (built.status != MANO_OK) {
        free(key.text);
        free(built.text);

        return fail_with(built.status,
                         built.status == MANO_ERR_INVALID
                             ? make_error("Invalid chat request")
                             : make_error("Failed to build the chat request"));
    }

    mano_http_request_t request = mano_http_request_default();

    mano_online_text_buffer_t authorization = {0};

    mano_status_t status =
        mano_online_text_buffer_add(&authorization, "Bearer ", 7U);

    if (status == MANO_OK) {
        status = mano_online_text_buffer_add(&authorization, key.text,
                                             strlen(key.text));
    }

    if (status == MANO_OK) {
        status =
            mano_http_request_set_url(&request, endpoint, strlen(endpoint));
    }

    if (status == MANO_OK) {
        status = mano_http_request_set_body(
            &request, built.text, built.text == NULL ? 0U : strlen(built.text));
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

    mano_online_text_buffer_destroy(&authorization);
    free(key.text);
    free(built.text);

    if (status != MANO_OK) {
        mano_http_request_destroy(&request);

        return fail_with(status,
                         status == MANO_ERR_INVALID
                             ? make_error("Invalid chat request")
                             : make_error("Failed to build the chat request"));
    }

    request.stall_timeout_seconds = 0L;
    request.timeout_ms = CHAT_TIMEOUT_MS;

    chat_collect_context context = {0};
    context.cancelled = cancelled;
    context.user = user;

    mano_http_result_t transfer =
        mano_http_client_post(client->http, &request, chat_collect_cancelled,
                              chat_collect_body, &context);

    mano_http_request_destroy(&request);

    if (context.overflowed) {
        mano_http_result_destroy(&transfer);
        mano_online_text_buffer_destroy(&context.body);

        char *error =
            make_error("Chat completion response exceeded the body limit");

        result.status = error == NULL ? MANO_ERR_ALLOC : MANO_ERR_RANGE;
        result.error = error;
        return result;
    }

    if (context.allocation_failed) {
        mano_http_result_destroy(&transfer);
        mano_online_text_buffer_destroy(&context.body);
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    if (transfer.status != MANO_OK) {
        const mano_status_t transfer_status = transfer.status;

        mano_http_result_destroy(&transfer);
        mano_online_text_buffer_destroy(&context.body);

        return fail_with(transfer_status,
                         make_error("Failed to run the chat transfer"));
    }

    const char *body = context.body.data == NULL ? "" : context.body.data;
    const size_t body_size = context.body.count;

    if (transfer.cancelled || (cancelled != NULL && cancelled(user))) {
        mano_http_result_destroy(&transfer);
        mano_online_text_buffer_destroy(&context.body);

        return fail_with(MANO_ERR_STATE,
                         make_error("Chat completion cancelled"));
    }

    if (!transfer.completed) {
        const char *detail = transfer.error != NULL && transfer.error[0] != '\0'
                                 ? transfer.error
                                 : "transfer incomplete";

        const size_t detail_size = strcmp(detail, "transfer incomplete") == 0
                                       ? 19U
                                       : strlen(transfer.error);

        char *error = make_error_with_text("Chat completion failed: ", detail,
                                           detail_size);

        mano_http_result_destroy(&transfer);
        mano_online_text_buffer_destroy(&context.body);
        return fail_with(MANO_ERR_IO, error);
    }

    const long http_status = transfer.http_status;

    mano_http_result_destroy(&transfer);

    if (mano_request_status_failed(http_status)) {
        char *error = make_refusal_error(http_status, body, body_size);
        mano_online_text_buffer_destroy(&context.body);
        return fail_with(MANO_ERR_PARSE, error);
    }

    result = mano_chat_parse(body, body_size);
    mano_online_text_buffer_destroy(&context.body);
    return result;
}
