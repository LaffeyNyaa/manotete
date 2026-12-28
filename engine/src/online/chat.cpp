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

#include "manotete/engine/online/chat_client.h"
#include "manotete/engine/online/chat_parser.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/request.h"

namespace manotete::engine::online {
namespace {
constexpr std::string_view dashscope_chat_url =
    "https://maas.qianwenaiapi.com/compatible-mode/v1/chat/completions";

constexpr std::string_view tokenhub_chat_url =
    "https://tokenhub.tencentmaas.com/v1/chat/completions";

constexpr std::string_view deepseek_chat_url =
    "https://api.deepseek.com/chat/completions";

constexpr long chat_timeout_ms = 600000;

constexpr std::size_t chat_body_limit_bytes = std::size_t{8} * 1024 * 1024;

std::runtime_error refusal_error(long status, std::string_view body) {
    return std::runtime_error("Chat completion failed (HTTP " +
                              std::to_string(status) + ")" +
                              chat_parser::excerpt_suffix(body));
}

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

nlohmann::json tool_call_json(const chat_tool_call &call) {
    nlohmann::json function;
    function.update({{"name", call.name}});
    function.update({{"arguments", call.arguments}});

    nlohmann::json item;
    item.update({{"id", call.id}});
    item.update({{"type", "function"}});
    item.update({{"function", std::move(function)}});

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

struct chat_client::impl {
    http_client http;
};

chat_client::chat_client() : impl_(std::make_unique<impl>()) {}

chat_client::~chat_client() = default;

namespace {
void check_completion(const http_result &result, std::string_view body,
                      const std::function<bool()> &cancelled) {
    if (result.cancelled || (cancelled && cancelled())) {
        throw std::runtime_error("Chat completion cancelled");
    }

    if (!result.completed) {
        throw std::runtime_error(
            "Chat completion failed: " +
            (result.error.empty() ? "transfer incomplete" : result.error));
    }

    if (request_exchange::status_failed(result.status)) {
        throw refusal_error(result.status, body);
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

    check_completion(result, body, cancelled);

    return chat_parser::parse(body);
}
} // namespace manotete::engine::online
