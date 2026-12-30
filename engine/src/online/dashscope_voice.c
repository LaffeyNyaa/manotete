#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/online/base64.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/dashscope_json_reader.h"
#include "manotete/engine/online/dashscope_types.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/http_types.h"
#include "manotete/engine/online/json_writer.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/request.h"
#include "manotete/engine/online/request_types.h"
#include "manotete/engine/online/text_buffer.h"

static const char ENROLLMENT_MODEL[] = "voice-enrollment";
static const size_t VOICE_LIST_PAGE_SIZE = 100U;
static const size_t VOICE_LIST_PAGE_LIMIT = 20U;

struct mano_dashscope_client {
    mano_http_client_t *http;
};

static bool borrowed_text_valid(const char *text, size_t size) {
    return text != NULL || size == 0U;
}

void mano_dashscope_voice_entry_destroy(mano_dashscope_voice_entry_t *entry) {
    if (entry == NULL) {
        return;
    }

    free(entry->voice_id);
    free(entry->target_model);
    free(entry->status);
    entry->voice_id = NULL;
    entry->target_model = NULL;
    entry->status = NULL;
}

void mano_dashscope_voice_list_destroy(mano_dashscope_voice_list_t *entries) {
    if (entries == NULL) {
        return;
    }

    for (size_t index = 0U; index < entries->count; ++index) {
        mano_dashscope_voice_entry_destroy(&entries->items[index]);
    }

    free(entries->items);
    entries->items = NULL;
    entries->count = 0U;
    entries->capacity = 0U;
}

typedef struct voice_body_context {
    mano_online_text_buffer_t response;
    bool overflowed;
    bool allocation_failed;
} voice_body_context;

static bool voice_body_cancelled(void *user) {
    voice_body_context *context = user;
    return context->overflowed || context->allocation_failed;
}

static void voice_body_collect(const char *chunk, size_t chunk_size,
                               void *user) {
    voice_body_context *context = user;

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
        context->allocation_failed = true;
    }
}

// Posts one customization input (with the enrollment model) and parses the
// JSON answer, enforcing the response body limit and the non-streaming
// timeout. `*out` receives the owned parsed body on OK. Ownership of `input`
// passes to this function in every outcome.
static mano_status_t post_customization(const mano_dashscope_client_t *client,
                                        const char *api_key,
                                        size_t api_key_size, mano_json_t *input,
                                        mano_json_t **out) {
    *out = NULL;

    mano_json_t *body = mano_json_create_object();

    if (body == NULL) {
        mano_json_destroy(input);
        return MANO_ERR_ALLOC;
    }

    mano_status_t status = mano_json_writer_set_string(
        body, "model", ENROLLMENT_MODEL, sizeof(ENROLLMENT_MODEL) - 1U);

    if (status == MANO_OK) {
        status = mano_json_writer_set_child(body, "input", input);
        input = NULL;
    }

    mano_json_destroy(input);

    if (status != MANO_OK) {
        mano_json_destroy(body);
        return status;
    }

    const mano_provider_target_t target = {
        MANO_DASHSCOPE_BASE_URL,
        sizeof(MANO_DASHSCOPE_BASE_URL) - 1U,
        MANO_DASHSCOPE_CUSTOMIZATION_PATH,
        sizeof(MANO_DASHSCOPE_CUSTOMIZATION_PATH) - 1U,
    };

    mano_http_request_result_t built =
        mano_request_json_request(target, api_key, api_key_size, body, false);

    mano_json_destroy(body);

    if (built.status != MANO_OK) {
        return built.status;
    }

    built.request.timeout_ms = MANO_REQUEST_TIMEOUT_MS;

    voice_body_context context = {0};

    mano_http_result_t transfer = mano_http_client_post(
        client->http, &built.request, voice_body_cancelled, voice_body_collect,
        &context);

    mano_http_request_destroy(&built.request);

    const bool overflowed = context.overflowed;
    const bool allocation_failed = context.allocation_failed;

    const char *text =
        context.response.data == NULL ? "" : context.response.data;

    const size_t text_size = context.response.count;
    mano_online_text_buffer_destroy(&context.response);

    if (overflowed || allocation_failed) {
        mano_http_result_destroy(&transfer);
        return overflowed ? MANO_ERR_RANGE : MANO_ERR_ALLOC;
    }

    if (transfer.status != MANO_OK) {
        const mano_status_t transfer_status = transfer.status;
        mano_http_result_destroy(&transfer);
        return transfer_status;
    }

    if (!transfer.completed) {
        const mano_status_t reason =
            transfer.cancelled ? MANO_ERR_STATE : MANO_ERR_IO;

        mano_http_result_destroy(&transfer);
        return reason;
    }

    const bool failed_status = mano_request_status_failed(transfer.http_status);

    mano_http_result_destroy(&transfer);

    mano_json_t *parsed = NULL;

    const mano_status_t parse_status =
        mano_json_parse(text, text_size, &parsed);

    if (parse_status != MANO_OK) {
        return parse_status == MANO_ERR_ALLOC ? MANO_ERR_ALLOC : MANO_ERR_PARSE;
    }

    if (failed_status || mano_dashscope_json_reader_failed(parsed)) {
        mano_json_destroy(parsed);
        return MANO_ERR_PARSE;
    }

    *out = parsed;
    return MANO_OK;
}

mano_text_result_t
mano_dashscope_client_voice_create(const mano_dashscope_client_t *client,
                                   const char *api_key, size_t api_key_size,
                                   mano_voice_enrollment_t enrollment,
                                   const uint8_t *wav_bytes, size_t wav_size) {
    mano_text_result_t result = {0};

    if (client == NULL || !borrowed_text_valid(api_key, api_key_size) ||
        !borrowed_text_valid(enrollment.target_model,
                             enrollment.target_model_size) ||
        !borrowed_text_valid(enrollment.prefix, enrollment.prefix_size) ||
        (wav_bytes == NULL && wav_size != 0U)) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    const mano_text_result_t encoded =
        mano_online_base64_encode(wav_bytes, wav_size);

    if (encoded.status != MANO_OK) {
        result.status = encoded.status;
        return result;
    }

    mano_online_text_buffer_t audio = {0};

    mano_status_t status =
        mano_online_text_buffer_add(&audio, "data:audio/wav;base64,",
                                    sizeof("data:audio/wav;base64,") - 1U);

    if (status == MANO_OK) {
        status = mano_online_text_buffer_add(
            &audio, encoded.text,
            encoded.text == NULL ? 0U : strlen(encoded.text));
    }

    free(encoded.text);

    if (status != MANO_OK) {
        mano_online_text_buffer_destroy(&audio);
        result.status = status;
        return result;
    }

    mano_json_t *input = mano_json_create_object();

    if (input == NULL) {
        mano_online_text_buffer_destroy(&audio);
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    status = mano_json_writer_set_string(input, "action", "create_voice",
                                         sizeof("create_voice") - 1U);

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(input, "target_model",
                                             enrollment.target_model,
                                             enrollment.target_model_size);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(input, "prefix", enrollment.prefix,
                                             enrollment.prefix_size);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(input, "audio", audio.data,
                                             audio.count);
    }

    mano_online_text_buffer_destroy(&audio);

    if (status != MANO_OK) {
        mano_json_destroy(input);
        result.status = status;
        return result;
    }

    mano_json_t *parsed = NULL;
    status = post_customization(client, api_key, api_key_size, input, &parsed);

    if (status != MANO_OK) {
        result.status = status;
        return result;
    }

    const mano_json_t *output = mano_json_get(parsed, "output", 6U);

    const mano_json_t *voice_id =
        output != NULL && output->kind == MANO_JSON_OBJECT
            ? mano_json_get(output, "voice_id", 8U)
            : NULL;

    if (voice_id == NULL || voice_id->kind != MANO_JSON_STRING) {
        mano_json_destroy(parsed);
        result.status = MANO_ERR_PARSE;
        return result;
    }

    result.text = mano_text_duplicate(voice_id->text, voice_id->text_size);
    mano_json_destroy(parsed);

    result.status = result.text == NULL ? MANO_ERR_ALLOC : MANO_OK;
    return result;
}

// Builds one `list_voice` page input.
static mano_status_t build_list_input(const char *prefix, size_t prefix_size,
                                      size_t page_index, mano_json_t **out) {
    mano_json_t *input = mano_json_create_object();

    if (input == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_status_t status = mano_json_writer_set_string(
        input, "action", "list_voice", sizeof("list_voice") - 1U);

    if (status == MANO_OK) {
        status =
            mano_json_writer_set_string(input, "prefix", prefix, prefix_size);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_number(input, "page_size",
                                             (double)VOICE_LIST_PAGE_SIZE);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_number(input, "page_index",
                                             (double)page_index);
    }

    if (status != MANO_OK) {
        mano_json_destroy(input);
        return status;
    }

    *out = input;
    return MANO_OK;
}

static mano_status_t
push_voice_entry(mano_dashscope_voice_list_t *list,
                 const mano_dashscope_voice_entry_t *entry) {
    if (list->count == list->capacity) {
        const size_t capacity = list->capacity == 0U ? 8U : list->capacity * 2U;

        if (capacity <= list->capacity ||
            capacity > SIZE_MAX / sizeof(*list->items)) {
            return MANO_ERR_RANGE;
        }

        mano_dashscope_voice_entry_t *items =
            realloc(list->items, capacity * sizeof(*items));

        if (items == NULL) {
            return MANO_ERR_ALLOC;
        }

        list->items = items;
        list->capacity = capacity;
    }

    list->items[list->count++] = *entry;
    return MANO_OK;
}

// Appends every object item of `voice_list` to `entries`.
static mano_status_t
append_voice_entries(const mano_json_t *voice_list,
                     mano_dashscope_voice_list_t *entries) {
    for (const mano_json_t *item = voice_list->child; item != NULL;
         item = item->next) {
        if (item->kind != MANO_JSON_OBJECT) {
            continue;
        }

        mano_dashscope_voice_entry_t entry = {0};

        const mano_status_t status =
            mano_dashscope_json_reader_voice_entry_of(item, &entry);

        if (status != MANO_OK) {
            return status;
        }

        const mano_status_t push_status = push_voice_entry(entries, &entry);

        if (push_status != MANO_OK) {
            mano_dashscope_voice_entry_destroy(&entry);
            return push_status;
        }
    }

    return MANO_OK;
}

// Reports whether the service announced more pages than `entry_count`.
static bool has_more_pages(const mano_json_t *output, size_t entry_count) {
    const mano_json_t *total_count = mano_json_get(output, "total_count", 11U);

    if (total_count == NULL || total_count->kind != MANO_JSON_NUMBER) {
        return false;
    }

    const double raw = total_count->value.number;

    if (raw < 0.0 || raw >= (double)SIZE_MAX) {
        return false;
    }

    return entry_count < (size_t)raw;
}

mano_dashscope_voice_list_result_t
mano_dashscope_client_voice_list(const mano_dashscope_client_t *client,
                                 const char *api_key, size_t api_key_size,
                                 const char *prefix, size_t prefix_size) {
    mano_dashscope_voice_list_result_t result = {0};

    if (client == NULL || !borrowed_text_valid(api_key, api_key_size) ||
        !borrowed_text_valid(prefix, prefix_size)) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    mano_dashscope_voice_list_t entries = {0};
    mano_status_t status = MANO_OK;

    for (size_t page_index = 0U;
         status == MANO_OK && page_index < VOICE_LIST_PAGE_LIMIT;
         ++page_index) {
        mano_json_t *input = NULL;
        status = build_list_input(prefix, prefix_size, page_index, &input);

        if (status != MANO_OK) {
            break;
        }

        mano_json_t *parsed = NULL;

        status =
            post_customization(client, api_key, api_key_size, input, &parsed);

        if (status != MANO_OK) {
            break;
        }

        const mano_json_t *output = mano_json_get(parsed, "output", 6U);

        if (output == NULL || output->kind != MANO_JSON_OBJECT) {
            mano_json_destroy(parsed);
            status = MANO_ERR_PARSE;
            break;
        }

        const mano_json_t *list =
            mano_json_get(output, "voice_list", sizeof("voice_list") - 1U);

        if (list != NULL && list->kind == MANO_JSON_ARRAY) {
            status = append_voice_entries(list, &entries);
        }

        const bool more =
            status == MANO_OK && has_more_pages(output, entries.count);

        mano_json_destroy(parsed);

        if (status == MANO_OK && !more) {
            break;
        }
    }

    if (status != MANO_OK) {
        mano_dashscope_voice_list_destroy(&entries);
        result.status = status;
        return result;
    }

    result.status = MANO_OK;
    result.voices = entries;
    return result;
}

mano_status_t
mano_dashscope_client_voice_delete(const mano_dashscope_client_t *client,
                                   const char *api_key, size_t api_key_size,
                                   const char *voice_id, size_t voice_id_size) {
    if (client == NULL || !borrowed_text_valid(api_key, api_key_size) ||
        !borrowed_text_valid(voice_id, voice_id_size)) {
        return MANO_ERR_INVALID;
    }

    mano_json_t *input = mano_json_create_object();

    if (input == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_status_t status = mano_json_writer_set_string(
        input, "action", "delete_voice", sizeof("delete_voice") - 1U);

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(input, "voice_id", voice_id,
                                             voice_id_size);
    }

    if (status != MANO_OK) {
        mano_json_destroy(input);
        return status;
    }

    mano_json_t *parsed = NULL;
    status = post_customization(client, api_key, api_key_size, input, &parsed);
    mano_json_destroy(parsed);
    return status;
}
