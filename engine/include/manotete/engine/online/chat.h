#ifndef MANOTETE_ENGINE_ONLINE_CHAT_H
#define MANOTETE_ENGINE_ONLINE_CHAT_H

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/online/online_providers.h"

namespace manotete::engine::online {
/// One tool the model may call; `parameters_json` holds the JSON schema
/// object text sent with the request.
struct chat_tool {
    std::string name;
    std::string description;
    std::string parameters_json;
};

struct chat_tool_call {
    std::string id;
    std::string name;
    std::string arguments;
};

/// One conversation message in the OpenAI-compatible wire shape; role is
/// "system", "user", "assistant" or "tool".
struct chat_message {
    std::string role;
    std::string content;
    std::string tool_call_id;
    std::vector<chat_tool_call> tool_calls;
};

/// The token accounting of one completed call, taken verbatim from the
/// provider's usage object.
struct chat_usage {
    std::uint32_t prompt_tokens = 0;
    std::uint32_t completion_tokens = 0;
    std::uint32_t total_tokens = 0;
    std::uint32_t cached_tokens = 0;
    bool has_cached_tokens = false;
};

struct chat_result {
    std::string content;
    std::string reasoning;
    std::vector<chat_tool_call> tool_calls;
    std::string finish_reason;
    chat_usage usage;
};

/// The call configuration: provider is a provider id, model the model name,
/// api_key the key (an empty key falls back to the provider's environment
/// variable through resolve_api_key). `thinking` sends the thinking enable
/// flag; `thinking_budget` greater than zero is sent as the thinking budget
/// and zero omits it.
struct chat_options {
    std::string provider;
    std::string model;
    std::string api_key;
    bool thinking = true;
    std::uint32_t thinking_budget = 0;
};

/// Builds the non-streaming JSON request body: the model, messages, the
/// explicit thinking flags, and the tools as OpenAI function tool objects whose
/// parameters come from parsing `parameters_json`. `stream` and
/// `stream_options` stay absent because a provider rejects a `stream_options`
/// object once `stream` is false.
/// @throws nlohmann::json::exception or std::bad_alloc on failure.
std::string chat_request_body(const chat_options &options,
                              const std::vector<chat_message> &messages,
                              const std::vector<chat_tool> &tools);

/// Parses one non-streaming completion response: `choices[0]`'s `finish_reason`
/// and `message` (content, reasoning_content or reasoning, tool calls) plus the
/// usage object.
/// @throws std::runtime_error for a body that is not a JSON object, a top-level
/// `error` object, missing or empty `choices`, and an answer carrying neither
/// content nor tool calls, so a silent empty turn never goes unnoticed.
/// @throws nlohmann::json::exception or std::bad_alloc on failure.
chat_result parse_chat_completion(std::string_view body);
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_CHAT_H
