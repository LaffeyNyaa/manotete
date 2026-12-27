#ifndef MANOTETE_ENGINE_ONLINE_REQUEST_H
#define MANOTETE_ENGINE_ONLINE_REQUEST_H

#include <cstddef>
#include <exception>
#include <functional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/engine/online/http.h"
#include "manotete/engine/online/request_types.h"

namespace manotete::engine::online {
/// Overall transfer timeout for the non-streaming provider calls: voice
/// enrollment and listing, translation and Fish Audio synthesis. None of them
/// delivers bytes until the provider has produced its whole answer, so only a
/// total timeout bounds a dead endpoint; a streaming speech call cannot use
/// one because it would cut a long utterance short.
inline constexpr long request_timeout_ms = 120000;

/// Caps a provider response so a broken or hostile endpoint cannot exhaust
/// memory in the worker thread that called it. Defined here because both the
/// shared exchange and the voice-customization poster enforce it.
inline constexpr std::size_t response_body_limit_bytes =
    std::size_t{8} * 1024 * 1024;

/// JSON request transport shared by the provider clients.
class request_exchange {
  public:
    /// @return True for statuses outside the 2xx range every provider accepts.
    static bool status_failed(long status);

    /// Builds a JSON POST to `target` carrying the bearer key; `sse` asks
    /// DashScope to stream server-sent events.
    /// @throws nlohmann::json::exception or std::bad_alloc on failure.
    static http_request json_request(provider_target target,
                                     const std::string &api_key,
                                     const nlohmann::json &body,
                                     bool sse = false);

    /// Posts `request` with `cancelled` and parses whatever came back, leaving
    /// the provider-specific failure payload to the caller.
    /// @throws std::runtime_error, nlohmann::json::exception, or std::bad_alloc
    /// on failure.
    static json_exchange exchange_json(const http_client &http,
                                       const http_request &request,
                                       const std::function<bool()> &cancelled);

    /// Reports an exception that escaped a provider call, so every provider's
    /// boundary picks the same level and key for it.
    static void log_unexpected(const std::exception &error);

    /// Reports an exception of an unknown type the same way.
    static void log_unexpected();
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_REQUEST_H
