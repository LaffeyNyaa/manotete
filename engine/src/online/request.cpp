#include "manotete/engine/online/request.h"

#include <exception>
#include <functional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/http.h"

namespace manotete::engine::online::request_detail {

bool status_failed(long status) { return status < 200 || status >= 300; }

http_request json_request(const std::string &base_url, const std::string &path,
                          const std::string &api_key,
                          const nlohmann::json &body, bool sse) {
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

json_exchange exchange_json(const http_client &http,
                            const http_request &request,
                            const std::function<bool()> &cancelled) {
    json_exchange exchange;
    std::string response;

    const http_result result =
        http.post(request, cancelled, [&response](std::string_view bytes) {
            response.append(bytes);
        });

    if (result.cancelled || !result.completed) {
        return exchange;
    }

    if (cancelled && cancelled()) {
        return exchange;
    }

    exchange.body = nlohmann::json::parse(response, nullptr, false);

    if (exchange.body.is_discarded() || status_failed(result.status)) {
        return json_exchange();
    }

    exchange.completed = true;

    return exchange;
}

void log_unexpected(const std::exception &error) {
    core::log_warning(i18n::key::logUnexpectedError, error.what());
}

void log_unexpected() {
    core::log_warning(i18n::key::logUnexpectedErrorUnknown);
}

} // namespace manotete::engine::online::request_detail
