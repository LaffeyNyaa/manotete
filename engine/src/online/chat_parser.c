#include "manotete/engine/online/chat_parser.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_types.h"
#include "manotete/engine/online/text_buffer.h"

// The longest raw body excerpt appended to a chat error message.
static const size_t ERROR_EXCERPT_LIMIT = 512U;

// One member of `object`; the node is borrowed from `object`.
static const mano_json_t *find_member(const mano_json_t *object,
                                      const char *key) {
    return mano_json_get(object, key, strlen(key));
}

// Copies a string member of `object`; a missing or non-string member yields an
// empty text, and NULL reports an allocation failure.
static char *read_text(const mano_json_t *object, const char *key) {
    const mano_json_t *value = find_member(object, key);

    if (value == NULL || value->kind != MANO_JSON_STRING) {
        return mano_text_duplicate("", 0U);
    }

    return mano_text_duplicate(value->text, value->text_size);
}

// Copies the reasoning text of a message: `reasoning_content` wins over
// `reasoning`; NULL reports an allocation failure.
static char *read_reasoning(const mano_json_t *message) {
    const mano_json_t *content = find_member(message, "reasoning_content");

    if (content != NULL && content->kind == MANO_JSON_STRING) {
        return mano_text_duplicate(content->text, content->text_size);
    }

    return read_text(message, "reasoning");
}

// Reads a count member as an unsigned 32-bit word truncated toward zero; the
// caller keeps its previous value when this returns false.
static mano_status_t read_u32(const mano_json_t *object, const char *key,
                              uint32_t *out) {
    const mano_json_t *value = find_member(object, key);

    if (value == NULL || value->kind != MANO_JSON_NUMBER) {
        return MANO_ERR_PARSE;
    }

    const double raw = value->value.number;

    if (!(raw >= 0.0) || !(raw <= 4294967295.0)) {
        return MANO_ERR_PARSE;
    }

    *out = (uint32_t)raw;
    return MANO_OK;
}

// Appends " (<body bytes> bytes): <sanitized preview>" to `out`; a body that
// is only whitespace appends nothing.
static mano_status_t append_excerpt(const char *body, size_t body_size,
                                    mano_online_text_buffer_t *out) {
    size_t offset = 0U;
    size_t length = 0U;

    mano_utf8_trim_ascii(body, body_size, &offset, &length);

    if (length == 0U) {
        return MANO_OK;
    }

    const char *trimmed = body + offset;
    size_t cut = 0U;

    while (cut < length && cut < ERROR_EXCERPT_LIMIT) {
        cut = mano_utf8_next(trimmed, length, cut);
    }

    char prefix[64];

    const int prefix_length =
        snprintf(prefix, sizeof(prefix), " (%zu bytes): ", body_size);

    if (prefix_length < 0 || (size_t)prefix_length >= sizeof(prefix)) {
        return MANO_ERR_RANGE;
    }

    // The sanitized preview never exceeds the cut bytes plus a terminator.
    char *buffer = malloc(cut + 1U);

    if (buffer == NULL) {
        return MANO_ERR_ALLOC;
    }

    size_t written = 0U;

    mano_status_t status =
        mano_utf8_sanitize_display(trimmed, cut, buffer, cut + 1U, &written);

    if (status == MANO_OK) {
        status =
            mano_online_text_buffer_add(out, prefix, (size_t)prefix_length);
    }

    if (status == MANO_OK) {
        status = mano_online_text_buffer_add(out, buffer, written);
    }

    free(buffer);
    return status;
}

// Builds "<prefix><excerpt of body>"; NULL reports an allocation failure.
static char *make_error_excerpt(const char *prefix, const char *body,
                                size_t body_size) {
    mano_online_text_buffer_t error = {0};

    mano_status_t status =
        mano_online_text_buffer_add(&error, prefix, strlen(prefix));

    if (status == MANO_OK) {
        status = append_excerpt(body, body_size, &error);
    }

    if (status != MANO_OK) {
        mano_online_text_buffer_destroy(&error);
        return NULL;
    }

    return mano_online_text_buffer_take(&error);
}

// Builds "Chat completion produced no content (finish_reason: <reason>)"
// error text; NULL reports an allocation failure.
static char *make_empty_content_error(const char *finish_reason) {
    static const char PREFIX[] =
        "Chat completion produced no content (finish_reason: ";

    mano_online_text_buffer_t error = {0};

    mano_status_t status =
        mano_online_text_buffer_add(&error, PREFIX, sizeof(PREFIX) - 1U);

    if (status == MANO_OK) {
        status = mano_online_text_buffer_add(&error, finish_reason,
                                             strlen(finish_reason));
    }

    if (status == MANO_OK) {
        status = mano_online_text_buffer_add_char(&error, ')');
    }

    if (status != MANO_OK) {
        mano_online_text_buffer_destroy(&error);
        return NULL;
    }

    return mano_online_text_buffer_take(&error);
}

static mano_status_t tool_call_list_reserve(mano_chat_tool_call_list_t *calls) {
    if (calls->count < calls->capacity) {
        return MANO_OK;
    }

    const size_t capacity = calls->capacity == 0U ? 4U : calls->capacity * 2U;

    if (capacity <= calls->capacity ||
        capacity > SIZE_MAX / sizeof(mano_chat_tool_call_t)) {
        return MANO_ERR_RANGE;
    }

    mano_chat_tool_call_t *grown =
        realloc(calls->items, capacity * sizeof(mano_chat_tool_call_t));

    if (grown == NULL) {
        return MANO_ERR_ALLOC;
    }

    calls->items = grown;
    calls->capacity = capacity;
    return MANO_OK;
}

static mano_status_t read_tool_calls(const mano_json_t *message,
                                     mano_chat_tool_call_list_t *out) {
    const mano_json_t *list = find_member(message, "tool_calls");

    if (list == NULL || list->kind != MANO_JSON_ARRAY) {
        return MANO_OK;
    }

    for (const mano_json_t *call = list->child; call != NULL;
         call = call->next) {
        if (call->kind != MANO_JSON_OBJECT) {
            continue;
        }

        const mano_json_t *function = find_member(call, "function");

        if (function == NULL || function->kind != MANO_JSON_OBJECT) {
            continue;
        }

        mano_chat_tool_call_t item = {0};

        item.id = read_text(call, "id");
        item.name = read_text(function, "name");
        item.arguments = read_text(function, "arguments");

        if (item.id == NULL || item.name == NULL || item.arguments == NULL) {
            mano_chat_tool_call_destroy(&item);
            return MANO_ERR_ALLOC;
        }

        const mano_status_t status = tool_call_list_reserve(out);

        if (status != MANO_OK) {
            mano_chat_tool_call_destroy(&item);
            return status;
        }

        out->items[out->count] = item;
        out->count += 1U;
    }

    return MANO_OK;
}

static void apply_usage(const mano_json_t *usage, mano_chat_usage_t *out) {
    uint32_t value = 0U;

    if (read_u32(usage, "prompt_tokens", &value) == MANO_OK) {
        out->prompt_tokens = value;
    }

    if (read_u32(usage, "completion_tokens", &value) == MANO_OK) {
        out->completion_tokens = value;
    }

    if (read_u32(usage, "total_tokens", &value) == MANO_OK) {
        out->total_tokens = value;
    }

    uint32_t cached = 0U;
    bool has_cached = false;
    const mano_json_t *details = find_member(usage, "prompt_tokens_details");

    if (details != NULL && details->kind == MANO_JSON_OBJECT) {
        has_cached = read_u32(details, "cached_tokens", &cached) == MANO_OK;
    }

    if (!has_cached && !out->has_cached_tokens) {
        has_cached =
            read_u32(usage, "prompt_cache_hit_tokens", &cached) == MANO_OK;
    }

    if (has_cached) {
        out->cached_tokens = cached;
        out->has_cached_tokens = true;
    }
}

static mano_chat_parse_result_t fail_parse(mano_chat_parse_result_t result,
                                           mano_status_t status, char *error) {
    if (error == NULL) {
        result.status = MANO_ERR_ALLOC;
    } else {
        result.status = status;
        result.error = error;
    }

    return result;
}

static mano_chat_parse_result_t
parse_document(const mano_json_t *parsed, const char *body, size_t body_size) {
    mano_chat_parse_result_t result = {MANO_OK, {0}, NULL};

    const mano_json_t *choices = find_member(parsed, "choices");

    if (choices == NULL || choices->kind != MANO_JSON_ARRAY ||
        choices->child == NULL) {
        return fail_parse(
            result, MANO_ERR_PARSE,
            make_error_excerpt("Chat completion response has no choices", body,
                               body_size));
    }

    const mano_json_t *choice = choices->child;

    if (choice->kind != MANO_JSON_OBJECT) {
        return fail_parse(
            result, MANO_ERR_PARSE,
            make_error_excerpt("Chat completion choice is not an object", body,
                               body_size));
    }

    mano_chat_completion_t completion = {0};

    completion.finish_reason = read_text(choice, "finish_reason");

    if (completion.finish_reason == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    const mano_json_t *message = find_member(choice, "message");

    if (message != NULL && message->kind == MANO_JSON_OBJECT) {
        completion.content = read_text(message, "content");
        completion.reasoning = read_reasoning(message);

        if (completion.content == NULL || completion.reasoning == NULL) {
            mano_chat_completion_destroy(&completion);
            result.status = MANO_ERR_ALLOC;
            return result;
        }

        const mano_status_t status =
            read_tool_calls(message, &completion.tool_calls);

        if (status != MANO_OK) {
            mano_chat_completion_destroy(&completion);
            result.status = status;
            return result;
        }
    }

    const mano_json_t *usage = find_member(parsed, "usage");

    if (usage != NULL && usage->kind == MANO_JSON_OBJECT) {
        apply_usage(usage, &completion.usage);
    }

    const bool no_content =
        completion.content == NULL || completion.content[0] == '\0';

    const bool no_calls = completion.tool_calls.items == NULL ||
                          completion.tool_calls.count == 0U;

    if (no_content && no_calls) {
        char *error = make_empty_content_error(completion.finish_reason);
        mano_chat_completion_destroy(&completion);
        return fail_parse(result, MANO_ERR_PARSE, error);
    }

    result.completion = completion;
    return result;
}

mano_chat_parse_result_t mano_chat_parse(const char *body, size_t body_size) {
    mano_chat_parse_result_t result = {MANO_OK, {0}, NULL};

    if (body == NULL && body_size != 0U) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    const char *text = body == NULL ? "" : body;

    mano_json_t *parsed = NULL;

    const mano_status_t parse_status =
        mano_json_parse(text, body_size, &parsed);

    if (parse_status != MANO_OK) {
        if (parse_status == MANO_ERR_ALLOC) {
            result.status = MANO_ERR_ALLOC;
            return result;
        }

        return fail_parse(
            result, MANO_ERR_PARSE,
            make_error_excerpt("Chat completion returned invalid JSON", text,
                               body_size));
    }

    if (parsed->kind != MANO_JSON_OBJECT) {
        mano_json_destroy(parsed);

        return fail_parse(
            result, MANO_ERR_PARSE,
            make_error_excerpt("Chat completion returned invalid JSON", text,
                               body_size));
    }

    const mano_json_t *error_object = find_member(parsed, "error");

    if (error_object != NULL && error_object->kind == MANO_JSON_OBJECT &&
        error_object->child != NULL) {
        char *message = read_text(error_object, "message");

        if (message == NULL) {
            mano_json_destroy(parsed);
            result.status = MANO_ERR_ALLOC;
            return result;
        }

        char *error = NULL;

        if (message[0] == '\0') {
            error =
                make_error_excerpt("Chat completion failed", text, body_size);
        } else {
            mano_online_text_buffer_t buffer = {0};

            mano_status_t status = mano_online_text_buffer_add(
                &buffer, "Chat completion failed: ", 22U);

            if (status == MANO_OK) {
                status = mano_online_text_buffer_add(&buffer, message,
                                                     strlen(message));
            }

            if (status == MANO_OK) {
                error = mano_online_text_buffer_take(&buffer);
            }

            mano_online_text_buffer_destroy(&buffer);
        }

        free(message);
        mano_json_destroy(parsed);
        return fail_parse(result, MANO_ERR_PARSE, error);
    }

    result = parse_document(parsed, text, body_size);
    mano_json_destroy(parsed);
    return result;
}

mano_status_t mano_chat_excerpt_suffix(const char *body, size_t body_size,
                                       mano_online_text_buffer_t *out) {
    if (out == NULL || (body == NULL && body_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (body_size == 0U) {
        return MANO_OK;
    }

    return append_excerpt(body, body_size, out);
}
