#include "manotete/engine/online/chat.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/online/chat_accumulator.h"
#include "manotete/engine/online/chat_client.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/request.h"
#include "manotete/engine/online/sse.h"
#include "manotete/engine/online/tokenhub_client.h"

namespace manotete::engine::online {
namespace {
/** The provider endpoints, as views because a chat run only ever reads the
    one it picked. */
constexpr std::string_view dashscope_chat_url =
    "https://maas.qianwenaiapi.com/compatible-mode/v1/chat/completions";

constexpr std::string_view tokenhub_chat_url =
    "https://tokenhub.tencentmaas.com/v1/chat/completions";

constexpr std::string_view deepseek_chat_url =
    "https://api.deepseek.com/chat/completions";

constexpr std::size_t error_excerpt_limit = 512;

std::string excerpt_suffix(const std::string &excerpt) {
    const std::string_view body = core::trim_ascii(excerpt);
    return body.empty() ? std::string() : std::string(": ").append(body);
}

std::runtime_error refusal_error(long status, const std::string &excerpt) {
    return std::runtime_error("Chat completion failed (HTTP " +
                              std::to_string(status) + ")" +
                              excerpt_suffix(excerpt));
}

std::optional<std::uint32_t> read_u32(const nlohmann::json &object,
                                      std::string_view key) {
    /* nlohmann's key lookups take std::string, not a view. */
    const std::string name{key};

    if (!object.contains(name) || !object.at(name).is_number()) {
        return std::nullopt;
    }

    const double raw = object.at(name).get<double>();

    if (raw < 0.0 || raw > 4294967295.0) {
        return std::nullopt;
    }

    return static_cast<std::uint32_t>(raw);
}

/** Keeps the earlier count when a later partial usage record omits a field. */
void assign_count(std::uint32_t &target,
                  const std::optional<std::uint32_t> value) {
    if (value.has_value()) {
        target = *value;
    }
}

std::string error_message_of(const nlohmann::json &error) {
    if (error.is_string()) {
        return error.get<std::string>();
    }

    if (error.is_object() && error.contains("message") &&
        error.at("message").is_string()) {
        return error.at("message").get<std::string>();
    }

    if (error.is_object() && error.contains("code") &&
        error.at("code").is_string()) {
        return error.at("code").get<std::string>();
    }

    return {};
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

/** The two live sinks of one stream, as pointers because a caller that only
    reads the finished result passes neither. Named, so the reasoning delta
    never lands in the content sink and the other way round. */
struct chat_sinks {
    const std::function<void(std::string_view)> *reasoning = nullptr;
    const std::function<void(std::string_view)> *content = nullptr;
};

/** One merge implementation for the pure accumulator and the live client,
    so the tested delta handling cannot drift from what the client runs. */
struct chat_stream {
    chat_result result;
    std::string error;
    bool done = false;
    std::map<std::uint32_t, chat_tool_call> tool_slots;

    void apply_data(const std::string &data, const chat_sinks &sinks);

    /** Folds one streamed choice's finish reason, content, reasoning and tool
        deltas into the running result and its sinks. */
    void apply_choice(const nlohmann::json &choice, const chat_sinks &sinks);

    void apply_usage(const nlohmann::json &usage);

    bool merge_tool_delta(const nlohmann::json &call);

    /** Rebuilds result.tool_calls in index order, so parallel calls keep
        their emission order. */
    void sync_tool_calls();
};

void chat_stream::apply_data(const std::string &data, const chat_sinks &sinks) {
    if (core::trim_ascii(data) == "[DONE]") {
        done = true;
        return;
    }

    const nlohmann::json parsed = nlohmann::json::parse(data, nullptr, false);

    if (parsed.is_discarded() || !parsed.is_object()) {
        return;
    }

    if (parsed.contains("error") && !parsed.at("error").is_null()) {
        error = error_message_of(parsed.at("error"));

        if (error.empty()) {
            error = "the provider reported an error";
        }

        return;
    }

    if (!parsed.contains("choices") || !parsed.at("choices").is_array()) {
        return;
    }

    for (const nlohmann::json &choice : parsed.at("choices")) {
        if (choice.is_object()) {
            apply_choice(choice, sinks);
        }
    }

    if (parsed.contains("usage") && parsed.at("usage").is_object()) {
        apply_usage(parsed.at("usage"));
    }
}

namespace {
void emit_piece(const std::string &piece, std::string &accumulated,
                const std::function<void(std::string_view)> *sink) {
    if (piece.empty()) {
        return;
    }

    accumulated += piece;

    if (sink != nullptr && *sink) {
        (*sink)(piece);
    }
}
} // namespace

void chat_stream::apply_choice(const nlohmann::json &choice,
                               const chat_sinks &sinks) {
    if (choice.contains("finish_reason") &&
        choice.at("finish_reason").is_string()) {
        const std::string reason =
            choice.at("finish_reason").get<std::string>();

        if (!reason.empty()) {
            result.finish_reason = reason;
        }
    }

    if (!choice.contains("delta") || !choice.at("delta").is_object()) {
        return;
    }

    const nlohmann::json &delta = choice.at("delta");

    if (delta.contains("content") && delta.at("content").is_string()) {
        emit_piece(delta.at("content").get<std::string>(), result.content,
                   sinks.content);
    }

    std::string reasoning;

    if (delta.contains("reasoning_content") &&
        delta.at("reasoning_content").is_string()) {
        reasoning = delta.at("reasoning_content").get<std::string>();
    } else if (delta.contains("reasoning") &&
               delta.at("reasoning").is_string()) {
        reasoning = delta.at("reasoning").get<std::string>();
    }

    emit_piece(reasoning, result.reasoning, sinks.reasoning);

    bool calls_changed = false;

    if (delta.contains("tool_calls") && delta.at("tool_calls").is_array()) {
        for (const nlohmann::json &call : delta.at("tool_calls")) {
            if (merge_tool_delta(call)) {
                calls_changed = true;
            }
        }
    }

    if (calls_changed) {
        sync_tool_calls();
    }
}

void chat_stream::apply_usage(const nlohmann::json &usage) {
    assign_count(result.usage.prompt_tokens, read_u32(usage, "prompt_tokens"));

    assign_count(result.usage.completion_tokens,
                 read_u32(usage, "completion_tokens"));

    assign_count(result.usage.total_tokens, read_u32(usage, "total_tokens"));

    std::optional<std::uint32_t> cached = std::nullopt;

    if (usage.contains("prompt_tokens_details") &&
        usage.at("prompt_tokens_details").is_object()) {
        cached = read_u32(usage.at("prompt_tokens_details"), "cached_tokens");
    }

    if (!cached.has_value() && !result.usage.has_cached_tokens) {
        cached = read_u32(usage, "prompt_cache_hit_tokens");
    }

    if (cached.has_value()) {
        result.usage.cached_tokens = *cached;
        result.usage.has_cached_tokens = true;
    }
}

bool chat_stream::merge_tool_delta(const nlohmann::json &call) {
    if (!call.is_object() || !call.contains("index") ||
        !call.at("index").is_number()) {
        return false;
    }

    const double raw_index = call.at("index").get<double>();

    if (raw_index < 0.0 || raw_index > 4294967295.0) {
        return false;
    }

    chat_tool_call &slot = tool_slots[static_cast<std::uint32_t>(raw_index)];

    bool changed = false;

    if (call.contains("id") && call.at("id").is_string()) {
        const std::string id = call.at("id").get<std::string>();

        if (!id.empty() && id != slot.id) {
            slot.id = id;
            changed = true;
        }
    }

    if (!call.contains("function") || !call.at("function").is_object()) {
        return changed;
    }

    const nlohmann::json &function = call.at("function");

    if (function.contains("name") && function.at("name").is_string()) {
        const std::string name = function.at("name").get<std::string>();

        if (!name.empty() && name != slot.name) {
            slot.name = name;
            changed = true;
        }
    }

    if (function.contains("arguments") &&
        function.at("arguments").is_string()) {
        const std::string arguments =
            function.at("arguments").get<std::string>();

        if (!arguments.empty()) {
            slot.arguments += arguments;
            changed = true;
        }
    }

    return changed;
}

void chat_stream::sync_tool_calls() {
    result.tool_calls.clear();
    result.tool_calls.reserve(tool_slots.size());

    std::ranges::transform(tool_slots, std::back_inserter(result.tool_calls),
                           [](const auto &entry) { return entry.second; });
}
} // namespace

std::string chat_request_body(const chat_options &options,
                              const std::vector<chat_message> &messages,
                              const std::vector<chat_tool> &tools) {
    nlohmann::json body;
    body.update({{"model", options.model}});

    nlohmann::json message_list = nlohmann::json::array();

    for (const chat_message &message : messages) {
        nlohmann::json item;
        item.update({{"role", message.role}});
        item.update({{"content", message.content}});

        if (message.role == "assistant" && !message.tool_calls.empty()) {
            nlohmann::json call_list = nlohmann::json::array();

            for (const chat_tool_call &call : message.tool_calls) {
                nlohmann::json call_item;
                call_item.update({{"id", call.id}});
                call_item.update({{"type", "function"}});

                nlohmann::json function;
                function.update({{"name", call.name}});
                function.update({{"arguments", call.arguments}});
                call_item.update({{"function", std::move(function)}});

                call_list.push_back(std::move(call_item));
            }

            item.update({{"tool_calls", std::move(call_list)}});
        }

        if (message.role == "tool") {
            item.update({{"tool_call_id", message.tool_call_id}});
        }

        message_list.push_back(std::move(item));
    }

    body.update({{"messages", std::move(message_list)}});
    body.update({{"stream", true}});

    nlohmann::json stream_options;
    stream_options.update({{"include_usage", true}});
    body.update({{"stream_options", std::move(stream_options)}});

    body.update({{"enable_thinking", options.thinking}});

    if (options.thinking_budget > 0) {
        body.update({{"thinking_budget", options.thinking_budget}});
    }

    if (!tools.empty()) {
        nlohmann::json tool_list = nlohmann::json::array();

        for (const chat_tool &tool : tools) {
            nlohmann::json tool_item;
            tool_item.update({{"type", "function"}});

            nlohmann::json function;
            function.update({{"name", tool.name}});
            function.update({{"description", tool.description}});

            const nlohmann::json parameters =
                nlohmann::json::parse(tool.parameters_json, nullptr, false);

            nlohmann::json parameters_value = parameters;

            if (parameters_value.is_discarded()) {
                parameters_value = nlohmann::json::object();
            }

            function.update({{"parameters", std::move(parameters_value)}});

            tool_item.update({{"function", std::move(function)}});
            tool_list.push_back(std::move(tool_item));
        }

        body.update({{"tools", std::move(tool_list)}});
    }

    return body.dump();
}

struct chat_accumulator::impl {
    chat_stream stream;
    sse_decoder decoder;
    std::vector<sse_event> events;
};

chat_accumulator::chat_accumulator() : impl_(std::make_unique<impl>()) {}

chat_accumulator::~chat_accumulator() = default;

void chat_accumulator::feed(std::string_view bytes) {
    if (bytes.empty() || impl_->stream.done) {
        return;
    }

    impl_->events.clear();
    sse_feed(impl_->decoder, bytes, impl_->events);

    for (const sse_event &event : impl_->events) {
        impl_->stream.apply_data(event.data, {});

        if (impl_->stream.done || !impl_->stream.error.empty()) {
            break;
        }
    }

    if (!impl_->stream.error.empty()) {
        throw std::runtime_error("Chat completion failed: " +
                                 impl_->stream.error);
    }
}

const chat_result &chat_accumulator::result() const {
    return impl_->stream.result;
}

bool chat_accumulator::done() const { return impl_->stream.done; }

struct chat_client::impl {
    http_client http;
};

chat_client::chat_client() : impl_(std::make_unique<impl>()) {}

chat_client::~chat_client() = default;

namespace {
void check_completion(const http_result &result, bool aborted,
                      const std::string &excerpt,
                      const std::function<bool()> &cancelled,
                      const std::string &abort_message) {
    if (aborted) {
        if (request_detail::status_failed(result.status)) {
            throw refusal_error(result.status, excerpt);
        }

        throw std::runtime_error(abort_message);
    }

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

chat_result chat_client::complete(
    const chat_options &options, const std::vector<chat_message> &messages,
    const std::vector<chat_tool> &tools, const std::function<bool()> &cancelled,
    const std::function<void(std::string_view)> &on_reasoning,
    const std::function<void(std::string_view)> &on_content) {
    const std::string endpoint{chat_endpoint(options.provider)};

    const std::string api_key =
        resolve_api_key(options.provider, options.api_key);

    if (api_key.empty()) {
        throw std::runtime_error("No API key for chat provider " +
                                 options.provider);
    }

    http_request request;
    request.url = endpoint;
    request.body = chat_request_body(options, messages, tools);

    request.headers = {
        {"Authorization", "Bearer " + api_key},
        {"Content-Type", "application/json"},
    };

    chat_stream stream;
    sse_decoder decoder;
    std::vector<sse_event> events;
    std::string excerpt;
    std::string abort_message;
    bool aborted = false;

    const auto on_bytes = [&](std::string_view bytes) {
        if (excerpt.size() < error_excerpt_limit) {
            excerpt.append(
                bytes.substr(0, error_excerpt_limit - excerpt.size()));
        }

        if (stream.done || aborted) {
            return;
        }

        events.clear();
        sse_feed(decoder, bytes, events);

        for (const sse_event &event : events) {
            stream.apply_data(event.data, {
                                              .reasoning = &on_reasoning,
                                              .content = &on_content,
                                          });

            if (stream.done) {
                break;
            }

            if (!stream.error.empty()) {
                abort_message = "Chat completion failed: " + stream.error;
                aborted = true;
                break;
            }
        }
    };

    const auto check_cancelled = [&]() -> bool {
        return aborted || (cancelled && cancelled());
    };

    const http_result result =
        impl_->http.post(request, check_cancelled, on_bytes);

    check_completion(result, aborted, excerpt, cancelled, abort_message);

    return std::move(stream.result);
}
} // namespace manotete::engine::online
