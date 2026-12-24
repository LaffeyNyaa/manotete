#include "manotete/engine/online/chat.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/online/chat_client.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/request.h"

namespace manotete::engine::online {
namespace {
/// The provider endpoints, as views because a chat run only ever reads the
/// one it picked.
constexpr std::string_view dashscope_chat_url =
    "https://maas.qianwenaiapi.com/compatible-mode/v1/chat/completions";

constexpr std::string_view tokenhub_chat_url =
    "https://tokenhub.tencentmaas.com/v1/chat/completions";

constexpr std::string_view deepseek_chat_url =
    "https://api.deepseek.com/chat/completions";

constexpr std::size_t error_excerpt_limit = 512;

/// A non-streaming provider sends nothing until the whole message is
/// generated, so the low-speed watchdog must be off and this total timeout is
/// the only bound that keeps a dead provider from pinning one of the bot
/// worker threads forever.
constexpr long chat_timeout_ms = 600000;

/// Caps a runaway response body so a broken or hostile provider cannot exhaust
/// memory in a worker thread.
constexpr std::size_t chat_body_limit_bytes = std::size_t{8} * 1024 * 1024;

std::string excerpt_suffix(std::string_view excerpt) {
    const std::string_view body = core::trim_ascii(excerpt);
    return body.empty() ? std::string() : std::string(": ").append(body);
}

std::runtime_error refusal_error(long status, const std::string &excerpt) {
    return std::runtime_error("Chat completion failed (HTTP " +
                              std::to_string(status) + ")" +
                              excerpt_suffix(excerpt));
}

/// The named member, or null when it is absent; nlohmann's key lookups take
/// std::string, not a view.
/// @throws nlohmann::json::exception on failure.
const nlohmann::json *find_member(const nlohmann::json &object,
                                  std::string_view key) {
    const std::string name{key};

    if (!object.contains(name)) {
        return nullptr;
    }

    return &object.at(name);
}

/// @throws nlohmann::json::exception on failure.
std::optional<std::uint32_t> read_u32(const nlohmann::json &object,
                                      std::string_view key) {
    const nlohmann::json *value = find_member(object, key);

    if (value == nullptr || !value->is_number()) {
        return std::nullopt;
    }

    const double raw = value->get<double>();

    if (raw < 0.0 || raw > 4294967295.0) {
        return std::nullopt;
    }

    return static_cast<std::uint32_t>(raw);
}

std::string read_text(const nlohmann::json &object, std::string_view key) {
    const nlohmann::json *value = find_member(object, key);

    if (value == nullptr || !value->is_string()) {
        return {};
    }

    return value->get<std::string>();
}

struct chat_helpers {
    static void assign_count(std::uint32_t &target,
                             const std::optional<std::uint32_t> value) {
        if (value.has_value()) {
            target = *value;
        }
    }

    /// Folds one usage object into the running totals; a field the provider
    /// omits keeps the value already accumulated.
    /// @throws nlohmann::json::exception on failure.
    static void apply_usage(const nlohmann::json &usage, chat_usage &out) {
        chat_helpers::assign_count(out.prompt_tokens,
                                   read_u32(usage, "prompt_tokens"));

        chat_helpers::assign_count(out.completion_tokens,
                                   read_u32(usage, "completion_tokens"));

        chat_helpers::assign_count(out.total_tokens,
                                   read_u32(usage, "total_tokens"));

        std::optional<std::uint32_t> cached = std::nullopt;

        if (usage.contains("prompt_tokens_details") &&
            usage.at("prompt_tokens_details").is_object()) {
            cached =
                read_u32(usage.at("prompt_tokens_details"), "cached_tokens");
        }

        if (!cached.has_value() && !out.has_cached_tokens) {
            cached = read_u32(usage, "prompt_cache_hit_tokens");
        }

        if (cached.has_value()) {
            out.cached_tokens = *cached;
            out.has_cached_tokens = true;
        }

        /// @throws nlohmann::json::exception on failure.
    }

    static void read_message(const nlohmann::json &choice,
                             chat_result &result) {
        const nlohmann::json *message = find_member(choice, "message");

        if (message == nullptr || !message->is_object()) {
            return;
        }

        result.content = read_text(*message, "content");
        result.reasoning = read_reasoning(*message);
        result.tool_calls = read_tool_calls(*message);
        /// @throws nlohmann::json::exception on failure.
    }

    static std::string read_reasoning(const nlohmann::json &message) {
        const nlohmann::json *content =
            find_member(message, "reasoning_content");

        if (content != nullptr && content->is_string()) {
            return content->get<std::string>();
        }

        return read_text(message, "reasoning");
        /// @throws nlohmann::json::exception on failure.
    }

    static chat_tool_call read_tool_call(const nlohmann::json &call) {
        chat_tool_call tool_call;
        tool_call.id = read_text(call, "id");
        const nlohmann::json &function = call.at("function");
        tool_call.name = read_text(function, "name");
        tool_call.arguments = read_text(function, "arguments");

        return tool_call;
    }

    /// @throws nlohmann::json::exception on failure.
    static std::vector<chat_tool_call>
    read_tool_calls(const nlohmann::json &message) {
        std::vector<chat_tool_call> calls;
        const nlohmann::json *list = find_member(message, "tool_calls");

        if (list == nullptr || !list->is_array()) {
            return calls;
        }

        for (const nlohmann::json &call : *list) {
            const nlohmann::json *function = find_member(call, "function");

            if (function != nullptr && function->is_object()) {
                calls.push_back(read_tool_call(call));
            }
        }

        return calls;
    }
};

/// @throws std::invalid_argument when the provider id is unknown.
std::string_view chat_endpoint(const std::string &provider) {
    if (provider == dashscope_provider_id) {
        return dashscope_chat_url;
    }

    if (provider == tokenhub_provider_id) {
        return tokenhub_chat_url;
    }

    if (provider == deepseek_provider_id) {
        return deepseek_chat_url;
    }

    throw std::invalid_argument("Unknown chat provider: " + provider);
}

/// @throws std::runtime_error when the body carries the provider's top-level
/// error object; an error without a message is reported with the body excerpt
/// instead.
void check_error_object(const nlohmann::json &parsed, std::string_view body) {
    const nlohmann::json *error = find_member(parsed, "error");

    if (error == nullptr || !error->is_object() || error->empty()) {
        return;
    }

    const std::string message = read_text(*error, "message");

    if (message.empty()) {
        throw std::runtime_error("Chat completion failed" +
                                 excerpt_suffix(body));
    }

    throw std::runtime_error("Chat completion failed: " + message);
}

/// The first choice, the only one a chat call reads; a body without one cannot
/// be acted on.
/// @throws std::runtime_error or nlohmann::json::exception on failure.
const nlohmann::json &first_choice(const nlohmann::json &parsed,
                                   std::string_view body) {
    const nlohmann::json *choices = find_member(parsed, "choices");

    if (choices == nullptr || !choices->is_array() || choices->empty()) {
        throw std::runtime_error("Chat completion response has no choices" +
                                 excerpt_suffix(body));
    }

    const nlohmann::json &choice = choices->front();

    if (!choice.is_object()) {
        throw std::runtime_error("Chat completion choice is not an object" +
                                 excerpt_suffix(body));
    }

    /// @throws nlohmann::json::exception on failure.
    return choice;
}

nlohmann::json tool_call_json(const chat_tool_call &call) {
    nlohmann::json function;
    function.update({{"name", call.name}});
    function.update({{"arguments", call.arguments}});

    nlohmann::json item;
    item.update({{"id", call.id}});
    item.update({{"type", "function"}});
    item.update({{"function", std::move(function)}});

    /// @throws nlohmann::json::exception on failure.
    return item;
}

nlohmann::json message_json(const chat_message &message) {
    nlohmann::json item;
    item.update({{"role", message.role}});
    item.update({{"content", message.content}});

    if (message.role == "assistant" && !message.tool_calls.empty()) {
        nlohmann::json calls = nlohmann::json::array();

        for (const chat_tool_call &call : message.tool_calls) {
            calls.push_back(tool_call_json(call));
        }

        item.update({{"tool_calls", std::move(calls)}});
    }

    if (message.role == "tool") {
        item.update({{"tool_call_id", message.tool_call_id}});
    }

    /// @throws nlohmann::json::exception on failure.
    return item;
}

nlohmann::json tool_json(const chat_tool &tool) {
    nlohmann::json parameters =
        nlohmann::json::parse(tool.parameters_json, nullptr, false);

    if (parameters.is_discarded()) {
        parameters = nlohmann::json::object();
    }

    nlohmann::json function;
    function.update({{"name", tool.name}});
    function.update({{"description", tool.description}});
    function.update({{"parameters", std::move(parameters)}});

    nlohmann::json item;
    item.update({{"type", "function"}});
    item.update({{"function", std::move(function)}});
    return item;
}
} // namespace

std::string chat_request_body(const chat_options &options,
                              const std::vector<chat_message> &messages,
                              const std::vector<chat_tool> &tools) {
    nlohmann::json message_list = nlohmann::json::array();

    for (const chat_message &message : messages) {
        message_list.push_back(message_json(message));
    }

    nlohmann::json body;
    body.update({{"model", options.model}});
    body.update({{"messages", std::move(message_list)}});
    body.update({{"enable_thinking", options.thinking}});

    if (options.thinking_budget > 0) {
        body.update({{"thinking_budget", options.thinking_budget}});
    }

    if (!tools.empty()) {
        nlohmann::json tool_list = nlohmann::json::array();

        for (const chat_tool &tool : tools) {
            tool_list.push_back(tool_json(tool));
        }

        body.update({{"tools", std::move(tool_list)}});
    }

    return body.dump();
}

chat_result parse_chat_completion(std::string_view body) {
    const nlohmann::json parsed =
        nlohmann::json::parse(std::string(body), nullptr, false);

    if (parsed.is_discarded() || !parsed.is_object()) {
        throw std::runtime_error("Chat completion returned invalid JSON" +
                                 excerpt_suffix(body));
    }

    check_error_object(parsed, body);
    const nlohmann::json &choice = first_choice(parsed, body);

    chat_result result;
    result.finish_reason = read_text(choice, "finish_reason");
    chat_helpers::read_message(choice, result);

    if (parsed.contains("usage") && parsed.at("usage").is_object()) {
        chat_helpers::apply_usage(parsed.at("usage"), result.usage);
    }

    if (result.content.empty() && result.tool_calls.empty()) {
        throw std::runtime_error(
            "Chat completion produced no content (finish_reason: " +
            result.finish_reason + ")");
    }

    return result;
}

struct chat_client::impl {
    http_client http;
};

chat_client::chat_client() : impl_(std::make_unique<impl>()) {}

/// @throws std::runtime_error on failure.
chat_client::~chat_client() = default;

namespace {
void check_completion(const http_result &result, const std::string &excerpt,
                      const std::function<bool()> &cancelled) {
    if (result.cancelled || (cancelled && cancelled())) {
        throw std::runtime_error("Chat completion cancelled");
    }

    if (!result.completed) {
        throw std::runtime_error(
            "Chat completion failed: " +
            (result.error.empty() ? "transfer incomplete" : result.error));
    }

    if (request_detail::status_failed(result.status)) {
        throw refusal_error(result.status, excerpt);
    }
}
} // namespace

chat_result chat_client::complete(const chat_options &options,
                                  const std::vector<chat_message> &messages,
                                  const std::vector<chat_tool> &tools,
                                  const std::function<bool()> &cancelled) {
    const std::string endpoint{chat_endpoint(options.provider)};

    const std::string api_key =
        resolve_api_key({.provider = options.provider, .key = options.api_key});

    if (api_key.empty()) {
        throw std::runtime_error("No API key for chat provider " +
                                 options.provider);
    }

    http_request request;
    request.url = endpoint;
    request.body = chat_request_body(options, messages, tools);
    request.stall_timeout_seconds = 0;
    request.timeout_ms = chat_timeout_ms;

    request.headers = {
        {"Authorization", "Bearer " + api_key},
        {"Content-Type", "application/json"},
    };

    std::string body;
    bool overflowed = false;

    const auto on_bytes = [&](std::string_view bytes) {
        if (body.size() + bytes.size() > chat_body_limit_bytes) {
            overflowed = true;

            throw std::runtime_error(
                "Chat completion response exceeded the body limit");
        }

        body.append(bytes);
    };

    const http_result result = impl_->http.post(request, cancelled, on_bytes);

    if (overflowed) {
        throw std::runtime_error(
            "Chat completion response exceeded the body limit");
    }

    const std::string excerpt = body.substr(0, error_excerpt_limit);

    check_completion(result, excerpt, cancelled);

    return parse_chat_completion(body);
}
} // namespace manotete::engine::online
