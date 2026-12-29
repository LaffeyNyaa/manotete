#ifndef MANO_ENGINE_ONLINE_CHAT_TYPES_H
#define MANO_ENGINE_ONLINE_CHAT_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"

/// One tool the model may call; `parameters_json` holds the JSON schema object
/// text sent with the request. Every text is borrowed for the call that builds
/// the request.
typedef struct mano_chat_tool {
    const char *name;
    size_t name_size;
    const char *description;
    size_t description_size;
    const char *parameters_json;
    size_t parameters_json_size;
} mano_chat_tool_t;

/// One tool call the model made, or one an assistant message reports back in a
/// later turn. Each text is owned and NUL-terminated, and a NULL field reads as
/// an empty string, so a zeroed value is a valid empty call.
typedef struct mano_chat_tool_call {
    char *id;
    char *name;
    char *arguments;
} mano_chat_tool_call_t;

/// A growable run of tool calls, used while parsing and inside a completion.
/// `items` is allocated by the callee and released by the caller together with
/// the object that owns it.
typedef struct mano_chat_tool_call_list {
    mano_chat_tool_call_t *items;
    size_t count;
    size_t capacity;
} mano_chat_tool_call_list_t;

/// One conversation message in the OpenAI-compatible wire shape; role is
/// "system", "user", "assistant" or "tool". Every text is borrowed for the call
/// that builds the request; `tool_calls` holds `tool_call_count` calls the
/// caller keeps alive for that call, and is read only for an "assistant"
/// message.
typedef struct mano_chat_message {
    const char *role;
    size_t role_size;
    const char *content;
    size_t content_size;
    const char *tool_call_id;
    size_t tool_call_id_size;
    const mano_chat_tool_call_t *tool_calls;
    size_t tool_call_count;
} mano_chat_message_t;

/// The token accounting of one completed call, taken verbatim from the
/// provider's usage object.
typedef struct mano_chat_usage {
    uint32_t prompt_tokens;
    uint32_t completion_tokens;
    uint32_t total_tokens;
    uint32_t cached_tokens;
    bool has_cached_tokens;
} mano_chat_usage_t;

/// One parsed non-streaming completion. `content`, `reasoning` and
/// `finish_reason` are owned texts; `tool_calls` is an owned run of calls whose
/// entries own their own texts. Release the whole value with
/// `mano_chat_completion_destroy`.
typedef struct mano_chat_completion {
    char *content;
    char *reasoning;
    mano_chat_tool_call_list_t tool_calls;
    char *finish_reason;
    mano_chat_usage_t usage;
} mano_chat_completion_t;

/// Result of a parsed completion: on OK `completion` is filled and `error` is
/// NULL; on failure `completion` is zeroed and `error` holds the technical
/// detail, or NULL when nothing was recorded. Release it with
/// `mano_chat_parse_result_destroy`.
typedef struct mano_chat_parse_result {
    mano_status_t status;
    mano_chat_completion_t completion;
    char *error;
} mano_chat_parse_result_t;

/// The call configuration: provider is a provider id, model the model name,
/// api_key the key (an empty key falls back to the provider's environment
/// variable through `mano_resolve_api_key`). `thinking` sends
/// the thinking enable flag; `thinking_budget` greater than zero is sent as the
/// thinking budget and zero omits it. All three texts are borrowed for the
/// call.
typedef struct mano_chat_options {
    const char *provider;
    size_t provider_size;
    const char *model;
    size_t model_size;
    const char *api_key;
    size_t api_key_size;
    bool thinking;
    uint32_t thinking_budget;
} mano_chat_options_t;

#endif // MANO_ENGINE_ONLINE_CHAT_TYPES_H
