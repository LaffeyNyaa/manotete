#pragma once

#include <exception>
#include <functional>
#include <string>

#include <nlohmann/json.hpp>

#include "manotete/engine/online/http.h"

namespace manotete::engine::online::request_detail {

/** True when `status` falls outside the 2xx range every provider treats as
    success. */
bool status_failed(long status);

/** Builds a JSON POST to `base_url` + `path` carrying the bearer key; `sse`
    asks DashScope to stream server-sent events. */
http_request json_request(const std::string &base_url, const std::string &path,
                          const std::string &api_key,
                          const nlohmann::json &body, bool sse = false);

/** One JSON POST and its parsed body. `completed` is false for a cancelled
    call, a broken transfer, a body that is not JSON and a non-2xx status, so a
    provider's own failure payload is checked only once `completed` holds:
    DashScope signals it with a top-level `code`, TokenHub with `error`. */
struct json_exchange {
    bool completed = false;
    nlohmann::json body;
};

/** Posts `request` with `cancelled` and parses whatever came back, leaving the
    provider-specific failure payload to the caller. */
json_exchange exchange_json(const http_client &http,
                            const http_request &request,
                            const std::function<bool()> &cancelled);

/** Reports an exception that escaped a provider call, so every provider's
    boundary picks the same level and key for it. */
void log_unexpected(const std::exception &error);

/** Reports an exception of an unknown type the same way. */
void log_unexpected();

} // namespace manotete::engine::online::request_detail
