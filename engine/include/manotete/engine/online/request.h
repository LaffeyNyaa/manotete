#pragma once

#include <string>

#include <nlohmann/json.hpp>

#include "manotete/engine/online/http.h"

namespace manotete::engine::online::request_detail {

/** True when `status` falls outside the 2xx range every provider treats as
    success. */
inline bool status_failed(long status) { return status < 200 || status >= 300; }

/** Builds a JSON POST to `base_url` + `path` carrying the bearer key; `sse`
    asks DashScope to stream server-sent events. */
inline http_request json_request(const std::string &base_url,
                                 const std::string &path,
                                 const std::string &api_key,
                                 const nlohmann::json &body, bool sse = false) {
    http_request request;
    request.url = base_url + path;
    request.body = body.dump();

    request.headers = {{"Authorization", "Bearer " + api_key},
                       {"Content-Type", "application/json"}};

    if (sse) {
        request.headers.emplace_back("X-DashScope-SSE", "enable");
    }

    return request;
}

} // namespace manotete::engine::online::request_detail
