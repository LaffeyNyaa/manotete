#include "manotete/engine/online/chat_parser.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/utf8.h"

namespace manotete::engine::online {
namespace {
constexpr std::size_t error_excerpt_limit = 512;

const nlohmann::json *find_member(const nlohmann::json &object,
                                  std::string_view key) {
    const std::string name{key};

    if (!object.contains(name)) {
        return nullptr;
    }

    return &object.at(name);
}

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

chat_tool_call read_tool_call(const nlohmann::json &call) {
    chat_tool_call tool_call;
    tool_call.id = read_text(call, "id");
    const nlohmann::json &function = call.at("function");
    tool_call.name = read_text(function, "name");
    tool_call.arguments = read_text(function, "arguments");

    return tool_call;
}

std::vector<chat_tool_call> read_tool_calls(const nlohmann::json &message) {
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

std::string read_reasoning(const nlohmann::json &message) {
    const nlohmann::json *content = find_member(message, "reasoning_content");

    if (content != nullptr && content->is_string()) {
        return content->get<std::string>();
    }

    return read_text(message, "reasoning");
}

void check_error_object(const nlohmann::json &parsed, std::string_view body) {
    const nlohmann::json *error = find_member(parsed, "error");

    if (error == nullptr || !error->is_object() || error->empty()) {
        return;
    }

    const std::string message = read_text(*error, "message");

    if (message.empty()) {
        throw std::runtime_error("Chat completion failed" +
                                 chat_parser::excerpt_suffix(body));
    }

    throw std::runtime_error("Chat completion failed: " + message);
}

const nlohmann::json &first_choice(const nlohmann::json &parsed,
                                   std::string_view body) {
    const nlohmann::json *choices = find_member(parsed, "choices");

    if (choices == nullptr || !choices->is_array() || choices->empty()) {
        throw std::runtime_error("Chat completion response has no choices" +
                                 chat_parser::excerpt_suffix(body));
    }

    const nlohmann::json &choice = choices->front();

    if (!choice.is_object()) {
        throw std::runtime_error("Chat completion choice is not an object" +
                                 chat_parser::excerpt_suffix(body));
    }

    return choice;
}
} // namespace

std::string chat_parser::excerpt_suffix(std::string_view body) {
    const std::string_view trimmed = core::trim_ascii(body);

    if (trimmed.empty()) {
        return {};
    }

    std::size_t cut = 0;

    while (cut < trimmed.size() && cut < error_excerpt_limit) {
        cut = core::utf8_next(trimmed, cut);
    }

    const std::string_view preview = trimmed.substr(0, cut);

    return std::string{" ("} + std::to_string(body.size()) +
           " bytes): " + core::sanitize_display_text(preview);
}

void chat_parser::assign_count(std::uint32_t &target,
                               std::optional<std::uint32_t> value) {
    if (value.has_value()) {
        target = *value;
    }
}

void chat_parser::apply_usage(const nlohmann::json &usage, chat_usage &out) {
    assign_count(out.prompt_tokens, read_u32(usage, "prompt_tokens"));

    assign_count(out.completion_tokens, read_u32(usage, "completion_tokens"));

    assign_count(out.total_tokens, read_u32(usage, "total_tokens"));

    std::optional<std::uint32_t> cached = std::nullopt;

    if (usage.contains("prompt_tokens_details") &&
        usage.at("prompt_tokens_details").is_object()) {
        cached = read_u32(usage.at("prompt_tokens_details"), "cached_tokens");
    }

    if (!cached.has_value() && !out.has_cached_tokens) {
        cached = read_u32(usage, "prompt_cache_hit_tokens");
    }

    if (cached.has_value()) {
        out.cached_tokens = *cached;
        out.has_cached_tokens = true;
    }
}

void chat_parser::read_message(const nlohmann::json &choice,
                               chat_result &result) {
    const nlohmann::json *message = find_member(choice, "message");

    if (message == nullptr || !message->is_object()) {
        return;
    }

    result.content = read_text(*message, "content");
    result.reasoning = read_reasoning(*message);
    result.tool_calls = read_tool_calls(*message);
}

chat_result chat_parser::parse(std::string_view body) {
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
    read_message(choice, result);

    if (parsed.contains("usage") && parsed.at("usage").is_object()) {
        apply_usage(parsed.at("usage"), result.usage);
    }

    if (result.content.empty() && result.tool_calls.empty()) {
        throw std::runtime_error(
            "Chat completion produced no content (finish_reason: " +
            result.finish_reason + ")");
    }

    return result;
}
} // namespace manotete::engine::online
