#include "manotete/engine/online/response_json.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/online/request.h"
#include "manotete/engine/online/request_types.h"
#include "manotete/engine/online/text_buffer.h"

// Copies a JSON string node into a new owned text; NULL reports an allocation
// failure.
static char *create_text_copy(const mano_json_t *node) {
    return mano_text_duplicate(node->text, node->text_size);
}

// The first message object inside `choices`; the text is a copy owned by the
// caller, or NULL when the array or its first entry carries no message text.
static char *choice_content(const mano_json_t *choices, bool *found) {
    *found = false;

    if (choices == NULL || choices->kind != MANO_JSON_ARRAY) {
        return NULL;
    }

    const mano_json_t *choice = choices->child;

    if (choice == NULL || choice->kind != MANO_JSON_OBJECT) {
        return NULL;
    }

    const mano_json_t *message = mano_json_get(choice, "message", 7U);

    if (message == NULL || message->kind != MANO_JSON_OBJECT) {
        return NULL;
    }

    const mano_json_t *content = mano_json_get(message, "content", 7U);

    if (content == NULL || content->kind != MANO_JSON_STRING) {
        return NULL;
    }

    *found = true;
    return create_text_copy(content);
}

static const mano_json_t *first_choices(const mano_json_t *body) {
    const mano_json_t *choices = mano_json_get(body, "choices", 7U);

    if (choices != NULL && choices->kind == MANO_JSON_ARRAY) {
        return choices;
    }

    const mano_json_t *output = mano_json_get(body, "output", 6U);

    if (output == NULL || output->kind != MANO_JSON_OBJECT) {
        return NULL;
    }

    const mano_json_t *nested = mano_json_get(output, "choices", 7U);

    return nested != NULL && nested->kind == MANO_JSON_ARRAY ? nested : NULL;
}

mano_response_text_result_t
mano_response_translation_text(const mano_json_t *body) {
    mano_response_text_result_t result = {0};

    if (body == NULL) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    if (body->kind != MANO_JSON_OBJECT) {
        result.status = MANO_OK;
        return result;
    }

    const mano_json_t *choices = mano_json_get(body, "choices", 7U);

    if (choices != NULL && choices->kind == MANO_JSON_ARRAY) {
        bool found = false;
        char *text = choice_content(choices, &found);

        if (!found) {
            result.status = MANO_OK;
            return result;
        }

        if (text == NULL) {
            result.status = MANO_ERR_ALLOC;
            return result;
        }

        result.status = MANO_OK;
        result.found = true;
        result.text = text;
        return result;
    }

    const mano_json_t *output = mano_json_get(body, "output", 6U);

    if (output == NULL || output->kind != MANO_JSON_OBJECT) {
        result.status = MANO_OK;
        return result;
    }

    const mano_json_t *text = mano_json_get(output, "text", 4U);

    if (text != NULL && text->kind == MANO_JSON_STRING) {
        result.text = create_text_copy(text);

        if (result.text == NULL) {
            result.status = MANO_ERR_ALLOC;
            return result;
        }

        result.status = MANO_OK;
        result.found = true;
        return result;
    }

    const mano_json_t *nested = mano_json_get(output, "choices", 7U);

    if (nested != NULL && nested->kind == MANO_JSON_ARRAY) {
        bool found = false;
        char *content = choice_content(nested, &found);

        if (!found) {
            result.status = MANO_OK;
            return result;
        }

        if (content == NULL) {
            result.status = MANO_ERR_ALLOC;
            return result;
        }

        result.status = MANO_OK;
        result.found = true;
        result.text = content;
        return result;
    }

    result.status = MANO_OK;
    return result;
}

bool mano_response_choice_blocked(const mano_json_t *body) {
    if (body == NULL || body->kind != MANO_JSON_OBJECT) {
        return false;
    }

    const mano_json_t *choices = first_choices(body);

    if (choices == NULL) {
        return false;
    }

    const mano_json_t *choice = choices->child;

    if (choice == NULL || choice->kind != MANO_JSON_OBJECT) {
        return false;
    }

    const mano_json_t *finish_reason =
        mano_json_get(choice, "finish_reason", 13U);

    if (finish_reason == NULL || finish_reason->kind != MANO_JSON_STRING) {
        return false;
    }

    return finish_reason->text_size == 9U &&
           memcmp(finish_reason->text, "sensitive", 9U) == 0;
}

mano_response_json_result_t mano_response_exchange_translation(
    const mano_http_client_t *http, mano_provider_target_t target,
    const char *api_key, size_t api_key_size, const mano_json_t *body,
    mano_cancelled_fn_t cancelled, mano_response_failed_fn_t failed,
    void *user) {
    mano_response_json_result_t result = {0};

    if (http == NULL || body == NULL) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    mano_http_request_result_t built =
        mano_request_json_request(target, api_key, api_key_size, body, false);

    if (built.status != MANO_OK) {
        result.status = built.status;
        return result;
    }

    built.request.timeout_ms = MANO_REQUEST_TIMEOUT_MS;

    mano_request_exchange_result_t exchange =
        mano_request_exchange_json(http, &built.request, cancelled, user);

    mano_http_request_destroy(&built.request);

    if (exchange.status != MANO_OK) {
        const mano_status_t status = exchange.status;

        mano_request_exchange_destroy(&exchange);
        result.status = status;
        return result;
    }

    if (!exchange.completed ||
        (failed != NULL && failed(exchange.body, user))) {
        mano_request_exchange_destroy(&exchange);
        result.status = MANO_OK;
        return result;
    }

    result.status = MANO_OK;
    result.body = exchange.body;
    exchange.body = NULL;
    return result;
}
