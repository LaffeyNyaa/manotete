#ifndef MANOTETE_ENGINE_ONLINE_RESPONSE_JSON_H
#define MANOTETE_ENGINE_ONLINE_RESPONSE_JSON_H

#include <functional>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "manotete/engine/online/http.h"
#include "manotete/engine/online/request.h"

namespace manotete::engine::online::response_json {
/// @return Parsed response only when the transfer completed with no provider
/// error payload.
/// @throws nlohmann::json::exception or std::bad_alloc on failure.
std::optional<nlohmann::json>
exchange_translation(const http_client &http,
                     request_detail::provider_target target,
                     const std::string &api_key, const nlohmann::json &body,
                     const std::function<bool()> &cancelled,
                     const std::function<bool(const nlohmann::json &)> &failed);

/// @return Translated text from `choices[0].message.content` or `output.text`,
/// or nullopt.
/// @throws nlohmann::json::exception on failure.
std::optional<std::string> translation_text(const nlohmann::json &body);

/// True when `choices[0]` reports a provider-blocked finish reason such as
/// TokenHub's `sensitive`.
/// @throws nlohmann::json::exception on failure.
bool choice_blocked(const nlohmann::json &body);
} // namespace manotete::engine::online::response_json

#endif // MANOTETE_ENGINE_ONLINE_RESPONSE_JSON_H
