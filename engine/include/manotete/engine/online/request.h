#ifndef MANOTETE_ENGINE_ONLINE_REQUEST_H
#define MANOTETE_ENGINE_ONLINE_REQUEST_H

#include <exception>
#include <functional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/engine/online/http.h"

namespace manotete::engine::online::request_detail {
/// @return True for statuses outside the 2xx range every provider accepts.
bool status_failed(long status);

/// Where a provider call goes: a path joined onto the provider's own base. The
/// two halves are plain text that used to sit next to each other in every
/// request builder, where one swap posts a bearer key to another site, so they
/// travel as one named value instead.
struct provider_target {
    std::string_view base_url;
    std::string_view path;
};

/// Builds a JSON POST to `target` carrying the bearer key; `sse` asks DashScope
/// to stream server-sent events.
/// @throws nlohmann::json::exception or std::bad_alloc on failure.
http_request json_request(provider_target target, const std::string &api_key,
                          const nlohmann::json &body, bool sse = false);

/// One JSON POST and its parsed body. `completed` is false for a cancelled
/// call, a broken transfer, a body that is not JSON and a non-2xx status, so a
/// provider's own failure payload is checked only once `completed` holds:
/// DashScope signals it with a top-level `code`, TokenHub with `error`.
struct json_exchange {
    bool completed = false;
    nlohmann::json body;
};

/// JSON request transport shared by the provider clients.
class request_exchange {
  public:
    /// Posts `request` with `cancelled` and parses whatever came back, leaving
    /// the provider-specific failure payload to the caller.
    /// @throws std::runtime_error, nlohmann::json::exception, or std::bad_alloc
    /// on failure.
    static json_exchange exchange_json(const http_client &http,
                                       const http_request &request,
                                       const std::function<bool()> &cancelled);
};

/// Reports an exception that escaped a provider call, so every provider's
/// boundary picks the same level and key for it.
void log_unexpected(const std::exception &error);

/// Reports an exception of an unknown type the same way.
void log_unexpected();
} // namespace manotete::engine::online::request_detail

#endif // MANOTETE_ENGINE_ONLINE_REQUEST_H
