#ifndef MANOTETE_ENGINE_ONLINE_RESPONSE_JSON_H
#define MANOTETE_ENGINE_ONLINE_RESPONSE_JSON_H

#include <functional>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "manotete/engine/online/http.h"
#include "manotete/engine/online/request.h"

namespace manotete::engine::online::response_json {
/// Posts one translation body to `target` and returns the parsed response only
/// when the transfer completed and `failed` finds no provider error payload.
std::optional<nlohmann::json>
exchange_translation(const http_client &http,
                     request_detail::provider_target target,
                     const std::string &api_key, const nlohmann::json &body,
                     const std::function<bool()> &cancelled,
                     const std::function<bool(const nlohmann::json &)> &failed);

/// The translated text a response carries, either as OpenAI-compatible
/// `choices[0].message.content` or as `output.text`; absent when no such
/// string exists.
std::optional<std::string> translation_text(const nlohmann::json &body);

/// True when `choices[0]` reports a provider-blocked finish reason such as
/// TokenHub's `sensitive`.
bool choice_blocked(const nlohmann::json &body);
} // namespace manotete::engine::online::response_json

#endif // MANOTETE_ENGINE_ONLINE_RESPONSE_JSON_H
