#include "manotete/engine/online/tokenhub_client.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/term.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/http_types.h"
#include "manotete/engine/online/json_writer.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/request.h"
#include "manotete/engine/online/request_types.h"
#include "manotete/engine/online/response_json.h"
#include "manotete/engine/online/response_json_types.h"
#include "manotete/engine/online/text_buffer.h"
#include "manotete/engine/online/translation.h"

#include "locales_embedded.h"

static const char BODY_LIMIT_MESSAGE[] =
    "provider response exceeded the body limit";

// Only the first ten glossary terms are sent as translation references.
static const size_t REFERENCE_LIMIT = 10U;

typedef struct language_code {
    const char *name;
    size_t name_size;
    const char *code;
    size_t code_size;
} language_code;

static const language_code LANGUAGE_CODES[] = {
    {"Chinese", 7U, "zh", 2U},
    {"English", 7U, "en", 2U},
    {"German", 6U, "de", 2U},
    {"Italian", 7U, "it", 2U},
    {"Portuguese", 10U, "pt", 2U},
    {"Spanish", 7U, "es", 2U},
    {"Japanese", 8U, "ja", 2U},
    {"Korean", 6U, "ko", 2U},
    {"French", 6U, "fr", 2U},
    {"Russian", 7U, "ru", 2U},
    {"Traditional Chinese", 19U, "zh-TR", 5U},
};

static const size_t LANGUAGE_CODE_COUNT =
    sizeof(LANGUAGE_CODES) / sizeof(LANGUAGE_CODES[0]);

const char *const mano_tokenhub_mt_model_ids[MANO_TOKENHUB_MT_MODEL_COUNT] = {
    MANO_TOKENHUB_MT_MODEL_ID,
    MANO_TOKENHUB_MT_PLUS_MODEL_ID,
    MANO_TOKENHUB_MT_PRO_MODEL_ID,
};

struct mano_tokenhub_client {
    mano_http_client_t *http;
};

typedef struct borrowed_text {
    const char *text;
    size_t size;
} borrowed_text;

static bool borrowed_text_valid(const char *text, size_t size) {
    return text != NULL || size == 0U;
}

// Maps a language name to the provider's code; an unlisted name is sent
// verbatim.
static borrowed_text target_code(const char *language, size_t language_size) {
    for (size_t index = 0U; index < LANGUAGE_CODE_COUNT; ++index) {
        if (mano_text_equals_literal(language, language_size,
                                     LANGUAGE_CODES[index].name)) {
            borrowed_text code = {LANGUAGE_CODES[index].code,
                                  LANGUAGE_CODES[index].code_size};

            return code;
        }
    }

    borrowed_text code = {language, language_size};
    return code;
}

// Reports whether `body` carries a provider error payload: an `error` member
// that is not null.
static bool service_error(const mano_json_t *body, void *user) {
    (void)user;
    const mano_json_t *error = mano_json_get(body, "error", 5U);
    return error != NULL && error->kind != MANO_JSON_NULL;
}

// Builds the `references` array of at most the first ten glossary terms.
static mano_status_t build_references(const mano_glossary_term_t *terms,
                                      size_t term_count, mano_json_t **out) {
    mano_json_t *references = mano_json_create_array();

    if (references == NULL) {
        return MANO_ERR_ALLOC;
    }

    const size_t count =
        term_count < REFERENCE_LIMIT ? term_count : REFERENCE_LIMIT;

    for (size_t index = 0U; index < count; ++index) {
        if (!borrowed_text_valid(terms[index].source,
                                 terms[index].source_size) ||
            !borrowed_text_valid(terms[index].target,
                                 terms[index].target_size)) {
            mano_json_destroy(references);
            return MANO_ERR_INVALID;
        }

        mano_json_t *reference = mano_json_create_object();

        if (reference == NULL) {
            mano_json_destroy(references);
            return MANO_ERR_ALLOC;
        }

        mano_status_t status =
            mano_json_writer_set_string(reference, "type", "term", 4U);

        if (status == MANO_OK) {
            status = mano_json_writer_set_string(reference, "text",
                                                 terms[index].source,
                                                 terms[index].source_size);
        }

        if (status == MANO_OK) {
            status = mano_json_writer_set_string(reference, "translation",
                                                 terms[index].target,
                                                 terms[index].target_size);
        }

        if (status == MANO_OK) {
            status = mano_json_writer_push_child(references, reference);
            reference = NULL;
        }

        mano_json_destroy(reference);

        if (status != MANO_OK) {
            mano_json_destroy(references);
            return status;
        }
    }

    *out = references;
    return MANO_OK;
}

mano_tokenhub_client_t *mano_tokenhub_client_create(void) {
    mano_tokenhub_client_t *client = calloc(1U, sizeof(mano_tokenhub_client_t));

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

void mano_tokenhub_client_destroy(mano_tokenhub_client_t *client) {
    if (client == NULL) {
        return;
    }

    mano_http_client_destroy(client->http);
    free(client);
}

bool mano_tokenhub_client_translate(const mano_tokenhub_client_t *client,
                                    const mano_translation_call_t *call,
                                    const mano_glossary_term_t *terms,
                                    size_t term_count,
                                    mano_cancelled_fn_t cancelled, void *user,
                                    char **out_text) {
    (void)user;

    if (client == NULL || call == NULL || out_text == NULL ||
        !borrowed_text_valid(call->api_key, call->api_key_size) ||
        !borrowed_text_valid(call->model, call->model_size) ||
        !borrowed_text_valid(call->text, call->text_size) ||
        !borrowed_text_valid(call->target_language,
                             call->target_language_size) ||
        (terms == NULL && term_count != 0U)) {
        return false;
    }

    mano_json_t *body = mano_json_create_object();
    mano_json_t *references = NULL;

    if (body == NULL) {
        mano_request_log_unexpected_unknown();
        return false;
    }

    mano_status_t status = mano_json_writer_set_string(
        body, "model", call->model, call->model_size);

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(body, "text", call->text,
                                             call->text_size);
    }

    if (status == MANO_OK) {
        const borrowed_text code =
            target_code(call->target_language, call->target_language_size);

        status =
            mano_json_writer_set_string(body, "target", code.text, code.size);
    }

    if (status == MANO_OK && terms != NULL && term_count > 0U) {
        status = build_references(terms, term_count, &references);
    }

    if (status == MANO_OK && references != NULL) {
        status = mano_json_writer_set_child(body, "references", references);
        references = NULL;
    }

    mano_json_destroy(references);

    if (status != MANO_OK) {
        mano_json_destroy(body);

        if (status == MANO_ERR_ALLOC) {
            mano_request_log_unexpected_unknown();
        }

        return false;
    }

    const mano_provider_target_t target = {
        MANO_TOKENHUB_BASE_URL,
        sizeof(MANO_TOKENHUB_BASE_URL) - 1U,
        MANO_TOKENHUB_TRANSLATION_PATH,
        sizeof(MANO_TOKENHUB_TRANSLATION_PATH) - 1U,
    };

    mano_response_json_result_t response = mano_response_exchange_translation(
        client->http, target, call->api_key, call->api_key_size, body,
        cancelled, service_error, NULL);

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

    if (response.body == NULL || mano_response_choice_blocked(response.body)) {
        mano_json_destroy(response.body);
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

    if (!text.found || text.text == NULL || text.text[0] == '\0') {
        free(text.text);
        return false;
    }

    *out_text = text.text;
    return true;
}
