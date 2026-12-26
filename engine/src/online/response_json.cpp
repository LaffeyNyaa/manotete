#include "manotete/engine/online/response_json.h"

#include <optional>
#include <string>

namespace manotete::engine::online::response_json {
namespace {
/// @throws nlohmann::json::exception on failure.
std::optional<std::string> choice_content(const nlohmann::json &choices) {
    if (!choices.is_array() || choices.empty()) {
        return std::nullopt;
    }

    const nlohmann::json &choice = choices.front();

    if (!choice.is_object() || !choice.contains("message") ||
        !choice.at("message").is_object()) {
        return std::nullopt;
    }

    const nlohmann::json &reply = choice.at("message");

    if (!reply.contains("content") || !reply.at("content").is_string()) {
        return std::nullopt;
    }

    return reply.at("content").get<std::string>();
}

/// The choice list either at the top level or inside DashScope's `output`
/// wrapper.
/// @throws nlohmann::json::exception on failure.
const nlohmann::json *first_choices(const nlohmann::json &body) {
    if (body.contains("choices") && body.at("choices").is_array()) {
        return &body.at("choices");
    }

    if (body.contains("output") && body.at("output").is_object()) {
        const nlohmann::json &output = body.at("output");

        if (output.contains("choices") && output.at("choices").is_array()) {
            return &output.at("choices");
        }
    }

    return nullptr;
}

/// Builds the translation POST with the shared total timeout, since a
/// translation delivers no bytes until the whole reply is generated.
/// @throws nlohmann::json::exception or std::bad_alloc on failure.
http_request translation_request(const request_detail::provider_target &target,
                                 const std::string &api_key,
                                 const nlohmann::json &body) {
    http_request request = request_detail::json_request(target, api_key, body);
    request.timeout_ms = request_detail::request_timeout_ms;
    return request;
}
} // namespace

std::optional<nlohmann::json> exchange_translation(
    const http_client &http, request_detail::provider_target target,
    const std::string &api_key, const nlohmann::json &body,
    const std::function<bool()> &cancelled,
    const std::function<bool(const nlohmann::json &)> &failed) {
    const request_detail::json_exchange exchange =
        request_detail::request_exchange::exchange_json(
            http, translation_request(target, api_key, body), cancelled);

    if (!exchange.completed || failed(exchange.body)) {
        return std::nullopt;
    }

    std::optional<nlohmann::json> result;
    result.emplace(exchange.body);
    return result;
}

std::optional<std::string> translation_text(const nlohmann::json &body) {
    if (body.contains("choices") && body.at("choices").is_array()) {
        return choice_content(body.at("choices"));
    }

    if (!body.contains("output") || !body.at("output").is_object()) {
        return std::nullopt;
    }

    const nlohmann::json &output = body.at("output");

    if (output.contains("text") && output.at("text").is_string()) {
        return output.at("text").get<std::string>();
    }

    if (output.contains("choices") && output.at("choices").is_array()) {
        return choice_content(output.at("choices"));
    }

    return std::nullopt;
}

bool choice_blocked(const nlohmann::json &body) {
    const nlohmann::json *choices = first_choices(body);

    if (choices == nullptr || choices->empty()) {
        return false;
    }

    const nlohmann::json &choice = choices->front();

    if (!choice.is_object() || !choice.contains("finish_reason") ||
        !choice.at("finish_reason").is_string()) {
        return false;
    }

    return choice.at("finish_reason").get<std::string>() == "sensitive";
}
} // namespace manotete::engine::online::response_json
