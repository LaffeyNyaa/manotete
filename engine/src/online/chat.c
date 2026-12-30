#include "manotete/engine/online/chat.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/online/chat_types.h"
#include "manotete/engine/online/json_writer.h"
#include "manotete/engine/online/text_buffer.h"

mano_chat_options_t mano_chat_options_default(void) {
    mano_chat_options_t options = {0};
    options.thinking = true;
    return options;
}

mano_status_t mano_chat_tool_call_init(mano_chat_tool_call_t *call,
                                       const char *id, size_t id_size,
                                       const char *name, size_t name_size,
                                       const char *arguments,
                                       size_t arguments_size) {
    if (call == NULL || (id == NULL && id_size != 0U) ||
        (name == NULL && name_size != 0U) ||
        (arguments == NULL && arguments_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_chat_tool_call_t built = {NULL, NULL, NULL};

    built.id = mano_text_duplicate(id, id_size);
    built.name = mano_text_duplicate(name, name_size);
    built.arguments = mano_text_duplicate(arguments, arguments_size);

    if (built.id == NULL || built.name == NULL || built.arguments == NULL) {
        mano_chat_tool_call_destroy(&built);
        return MANO_ERR_ALLOC;
    }

    *call = built;
    return MANO_OK;
}

void mano_chat_tool_call_destroy(mano_chat_tool_call_t *call) {
    if (call == NULL) {
        return;
    }

    free(call->id);
    free(call->name);
    free(call->arguments);
    call->id = NULL;
    call->name = NULL;
    call->arguments = NULL;
}

void mano_chat_tool_call_list_destroy(mano_chat_tool_call_list_t *list) {
    if (list == NULL) {
        return;
    }

    for (size_t index = 0U; index < list->count; ++index) {
        mano_chat_tool_call_destroy(&list->items[index]);
    }

    free(list->items);
    list->items = NULL;
    list->count = 0U;
    list->capacity = 0U;
}

void mano_chat_completion_destroy(mano_chat_completion_t *completion) {
    if (completion == NULL) {
        return;
    }

    free(completion->content);
    free(completion->reasoning);
    mano_chat_tool_call_list_destroy(&completion->tool_calls);
    free(completion->finish_reason);
    *completion = (mano_chat_completion_t){0};
}

void mano_chat_parse_result_destroy(mano_chat_parse_result_t *result) {
    if (result == NULL) {
        return;
    }

    mano_chat_completion_destroy(&result->completion);
    free(result->error);
    *result = (mano_chat_parse_result_t){0};
}

static bool is_role(const char *role, size_t role_size, const char *literal) {
    return mano_text_equals_literal(role, role_size, literal);
}

// One OpenAI function tool-call object: `{id, type: "function", function:
// {name, arguments}}`, with the function member set first to keep the wire
// order the original builder produced.
static mano_status_t append_tool_call_json(mano_json_t *list,
                                           const mano_chat_tool_call_t *call) {
    mano_json_t *item = mano_json_create_object();

    if (item == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_json_t *function = mano_json_create_object();

    if (function == NULL) {
        mano_json_destroy(item);
        return MANO_ERR_ALLOC;
    }

    // A NULL field of the borrowed call reads as an empty string, so a zeroed
    // call still produces a well-formed item.
    const char *id = call->id == NULL ? "" : call->id;
    const char *name = call->name == NULL ? "" : call->name;
    const char *arguments = call->arguments == NULL ? "" : call->arguments;

    mano_status_t status =
        mano_json_writer_set_string(function, "name", name, strlen(name));

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(function, "arguments", arguments,
                                             strlen(arguments));
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_child(item, "function", function);
        function = NULL;
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(item, "id", id, strlen(id));
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(item, "type", "function", 8U);
    }

    mano_json_destroy(function);

    if (status != MANO_OK) {
        mano_json_destroy(item);
        return status;
    }

    // push_child takes ownership of `item` in every outcome.
    return mano_json_writer_push_child(list, item);
}

static mano_status_t append_message_json(mano_json_t *list,
                                         const mano_chat_message_t *message) {
    if ((message->role == NULL && message->role_size != 0U) ||
        (message->content == NULL && message->content_size != 0U) ||
        (message->tool_call_id == NULL && message->tool_call_id_size != 0U) ||
        (message->tool_calls == NULL && message->tool_call_count != 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_json_t *item = mano_json_create_object();

    if (item == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_status_t status = mano_json_writer_set_string(
        item, "role", message->role, message->role_size);

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(item, "content", message->content,
                                             message->content_size);
    }

    if (status == MANO_OK &&
        is_role(message->role, message->role_size, "assistant") &&
        message->tool_call_count > 0U) {
        mano_json_t *calls = mano_json_create_array();

        if (calls == NULL) {
            status = MANO_ERR_ALLOC;
        }

        for (size_t index = 0U;
             index < message->tool_call_count && status == MANO_OK; ++index) {
            status = append_tool_call_json(calls, &message->tool_calls[index]);
        }

        if (status == MANO_OK) {
            status = mano_json_writer_set_child(item, "tool_calls", calls);
            calls = NULL;
        }

        mano_json_destroy(calls);
    }

    if (status == MANO_OK &&
        is_role(message->role, message->role_size, "tool")) {
        status = mano_json_writer_set_string(item, "tool_call_id",
                                             message->tool_call_id,
                                             message->tool_call_id_size);
    }

    if (status != MANO_OK) {
        mano_json_destroy(item);
        return status;
    }

    // push_child takes ownership of `item` in every outcome.
    return mano_json_writer_push_child(list, item);
}

static mano_status_t parse_parameters(const mano_chat_tool_t *tool,
                                      mano_json_t **out) {
    if (tool->parameters_json_size == 0U) {
        *out = mano_json_create_object();
        return *out == NULL ? MANO_ERR_ALLOC : MANO_OK;
    }

    mano_json_t *parameters = NULL;

    mano_status_t status = mano_json_parse(
        tool->parameters_json, tool->parameters_json_size, &parameters);

    if (status == MANO_ERR_ALLOC) {
        return status;
    }

    if (status != MANO_OK) {
        // An unparsable schema becomes an empty object so the request stays
        // well formed, exactly as the original parser fell back.
        parameters = mano_json_create_object();
        status = parameters == NULL ? MANO_ERR_ALLOC : MANO_OK;
    }

    *out = parameters;
    return status;
}

// One OpenAI function tool object: `{type: "function", function: {name,
// description, parameters}}`.
static mano_status_t append_tool_json(mano_json_t *list,
                                      const mano_chat_tool_t *tool) {
    if ((tool->name == NULL && tool->name_size != 0U) ||
        (tool->description == NULL && tool->description_size != 0U) ||
        (tool->parameters_json == NULL && tool->parameters_json_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    mano_json_t *parameters = NULL;

    mano_status_t status = parse_parameters(tool, &parameters);

    if (status != MANO_OK) {
        return status;
    }

    mano_json_t *function = mano_json_create_object();
    mano_json_t *item = mano_json_create_object();

    if (function == NULL || item == NULL) {
        mano_json_destroy(parameters);
        mano_json_destroy(function);
        mano_json_destroy(item);
        return MANO_ERR_ALLOC;
    }

    status = mano_json_writer_set_string(function, "name", tool->name,
                                         tool->name_size);

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(
            function, "description", tool->description, tool->description_size);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_child(function, "parameters", parameters);
        parameters = NULL;
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_child(item, "function", function);
        function = NULL;
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(item, "type", "function", 8U);
    }

    mano_json_destroy(parameters);
    mano_json_destroy(function);

    if (status != MANO_OK) {
        mano_json_destroy(item);
        return status;
    }

    // push_child takes ownership of `item` in every outcome.
    return mano_json_writer_push_child(list, item);
}

mano_text_result_t mano_chat_request_body(const mano_chat_options_t *options,
                                          const mano_chat_message_t *messages,
                                          size_t message_count,
                                          const mano_chat_tool_t *tools,
                                          size_t tool_count) {
    mano_text_result_t result = {0};

    if (options == NULL ||
        (options->model == NULL && options->model_size != 0U) ||
        (messages == NULL && message_count != 0U) ||
        (tools == NULL && tool_count != 0U)) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    mano_json_t *body = mano_json_create_object();
    mano_json_t *message_list = mano_json_create_array();

    if (body == NULL || message_list == NULL) {
        mano_json_destroy(body);
        mano_json_destroy(message_list);
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    mano_status_t status = mano_json_writer_set_string(
        body, "model", options->model, options->model_size);

    for (size_t index = 0U; index < message_count && status == MANO_OK;
         ++index) {
        status = append_message_json(message_list, &messages[index]);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_child(body, "messages", message_list);
        message_list = NULL;
    }

    mano_json_destroy(message_list);

    if (status == MANO_OK) {
        status = mano_json_writer_set_bool(body, "enable_thinking",
                                           options->thinking);
    }

    if (status == MANO_OK && options->thinking_budget > 0U) {
        status = mano_json_writer_set_number(body, "thinking_budget",
                                             (double)options->thinking_budget);
    }

    if (status == MANO_OK && tool_count > 0U) {
        mano_json_t *tool_list = mano_json_create_array();

        if (tool_list == NULL) {
            status = MANO_ERR_ALLOC;
        }

        for (size_t index = 0U; index < tool_count && status == MANO_OK;
             ++index) {
            status = append_tool_json(tool_list, &tools[index]);
        }

        if (status == MANO_OK) {
            status = mano_json_writer_set_child(body, "tools", tool_list);
            tool_list = NULL;
        }

        mano_json_destroy(tool_list);
    }

    if (status == MANO_OK) {
        result = mano_json_dump(body);
        mano_json_destroy(body);
        return result;
    }

    mano_json_destroy(body);
    result.status = status;
    return result;
}
