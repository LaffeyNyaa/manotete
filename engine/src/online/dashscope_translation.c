#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/term.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/dashscope_json_reader.h"
#include "manotete/engine/online/dashscope_types.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/http_types.h"
#include "manotete/engine/online/json_writer.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/request.h"
#include "manotete/engine/online/request_types.h"
#include "manotete/engine/online/response_json.h"
#include "manotete/engine/online/response_json_types.h"
#include "manotete/engine/online/translation.h"

#include "locales_embedded.h"

static const char BODY_LIMIT_MESSAGE[] =
    "provider response exceeded the body limit";

struct mano_dashscope_client {
    mano_http_client_t *http;
};

// Builds the glossary terms array of the translation options; each item
// carries the term source and target.
static mano_status_t build_term_list(const mano_glossary_term_t *terms,
                                     size_t term_count, mano_json_t **out) {
    mano_json_t *list = mano_json_create_array();

    if (list == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (size_t index = 0U; index < term_count; ++index) {
        if ((terms[index].source == NULL && terms[index].source_size != 0U) ||
            (terms[index].target == NULL && terms[index].target_size != 0U)) {
            mano_json_destroy(list);
            return MANO_ERR_INVALID;
        }

        mano_json_t *item = mano_json_create_object();

        if (item == NULL) {
            mano_json_destroy(list);
            return MANO_ERR_ALLOC;
        }

        mano_status_t status = mano_json_writer_set_string(
            item, "source", terms[index].source, terms[index].source_size);

        if (status == MANO_OK) {
            status = mano_json_writer_set_string(
                item, "target", terms[index].target, terms[index].target_size);
        }

        if (status == MANO_OK) {
            status = mano_json_writer_push_child(list, item);
            item = NULL;
        }

        mano_json_destroy(item);

        if (status != MANO_OK) {
            mano_json_destroy(list);
            return status;
        }
    }

    *out = list;
    return MANO_OK;
}

typedef struct translation_body_parts {
    mano_json_t *message;
    mano_json_t *message_list;
    mano_json_t *options;
    mano_json_t *terms;
    mano_json_t *parameters;
    mano_json_t *input;
    mano_json_t *body;
} translation_body_parts;

static void destroy_parts(translation_body_parts *parts) {
    mano_json_destroy(parts->message);
    mano_json_destroy(parts->message_list);
    mano_json_destroy(parts->options);
    mano_json_destroy(parts->terms);
    mano_json_destroy(parts->parameters);
    mano_json_destroy(parts->input);
    mano_json_destroy(parts->body);
}

// Builds the DashScope translation request body: one user message, the
// source/target language options with optional glossary terms, and the
// message result format.
static mano_status_t build_translation_body(const mano_translation_call_t *call,
                                            const mano_glossary_term_t *terms,
                                            size_t term_count,
                                            mano_json_t **out) {
    translation_body_parts parts = {0};

    parts.body = mano_json_create_object();
    parts.input = mano_json_create_object();
    parts.parameters = mano_json_create_object();
    parts.options = mano_json_create_object();
    parts.message = mano_json_create_object();
    parts.message_list = mano_json_create_array();

    mano_status_t status =
        parts.body == NULL || parts.input == NULL || parts.parameters == NULL ||
                parts.options == NULL || parts.message == NULL ||
                parts.message_list == NULL
            ? MANO_ERR_ALLOC
            : MANO_OK;

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(parts.message, "role", "user", 4U);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(parts.message, "content",
                                             call->text, call->text_size);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_push_child(parts.message_list, parts.message);
        parts.message = NULL;
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_child(parts.input, "messages",
                                            parts.message_list);

        parts.message_list = NULL;
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(parts.options, "source_lang",
                                             "auto", 4U);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(parts.options, "target_lang",
                                             call->target_language,
                                             call->target_language_size);
    }

    if (status == MANO_OK && terms != NULL && term_count > 0U) {
        status = build_term_list(terms, term_count, &parts.terms);
    }

    if (status == MANO_OK && parts.terms != NULL) {
        status =
            mano_json_writer_set_child(parts.options, "terms", parts.terms);

        parts.terms = NULL;
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_child(
            parts.parameters, "translation_options", parts.options);

        parts.options = NULL;
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(parts.parameters, "result_format",
                                             "message", 7U);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(parts.body, "model", call->model,
                                             call->model_size);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_child(parts.body, "input", parts.input);
        parts.input = NULL;
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_child(parts.body, "parameters",
                                            parts.parameters);

        parts.parameters = NULL;
    }

    if (status != MANO_OK) {
        destroy_parts(&parts);
        return status;
    }

    *out = parts.body;
    return MANO_OK;
}

static bool translation_service_failed(const mano_json_t *body, void *user) {
    (void)user;
    return mano_dashscope_json_reader_failed(body);
}

bool mano_dashscope_client_translate(const mano_dashscope_client_t *client,
                                     const mano_translation_call_t *call,
                                     const mano_glossary_term_t *terms,
                                     size_t term_count,
                                     mano_cancelled_fn_t cancelled, void *user,
                                     char **out_text) {
    (void)user;

    if (client == NULL || call == NULL || out_text == NULL ||
        (call->api_key == NULL && call->api_key_size != 0U) ||
        (call->model == NULL && call->model_size != 0U) ||
        (call->text == NULL && call->text_size != 0U) ||
        (call->target_language == NULL && call->target_language_size != 0U) ||
        (terms == NULL && term_count != 0U)) {
        return false;
    }

    mano_json_t *body = NULL;

    const mano_status_t build_status =
        build_translation_body(call, terms, term_count, &body);

    if (build_status != MANO_OK) {
        if (build_status == MANO_ERR_ALLOC) {
            mano_request_log_unexpected_unknown();
        }

        return false;
    }

    const mano_provider_target_t target = {
        MANO_DASHSCOPE_BASE_URL,
        sizeof(MANO_DASHSCOPE_BASE_URL) - 1U,
        MANO_DASHSCOPE_TRANSLATION_PATH,
        sizeof(MANO_DASHSCOPE_TRANSLATION_PATH) - 1U,
    };

    mano_response_json_result_t response = mano_response_exchange_translation(
        client->http, target, call->api_key, call->api_key_size, body,
        cancelled, translation_service_failed, NULL);

    mano_json_destroy(body);

    if (response.status != MANO_OK) {
        if (response.status == MANO_ERR_RANGE) {
            mano_request_log_unexpected(BODY_LIMIT_MESSAGE,
                                        sizeof(BODY_LIMIT_MESSAGE) - 1U);
        } else if (response.status == MANO_ERR_ALLOC) {
            mano_request_log_unexpected_unknown();
        }

        return false;
    }

    if (response.body == NULL) {
        return false;
    }

    const mano_response_text_result_t text =
        mano_response_translation_text(response.body);

    mano_json_destroy(response.body);

    if (text.status != MANO_OK) {
        if (text.status == MANO_ERR_ALLOC) {
            mano_request_log_unexpected_unknown();
        }

        return false;
    }

    if (!text.found || text.text == NULL) {
        free(text.text);
        return false;
    }

    *out_text = text.text;
    return true;
}
