#include "manotete/engine/online/request.h"

#include <cstddef>
#include <exception>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/online/http.h"

namespace manotete::engine::online::request_detail {
namespace {
/// Caps a provider response so a broken or hostile endpoint cannot exhaust
/// memory in the worker thread that called it.
constexpr std::size_t body_limit_bytes = std::size_t{8} * 1024 * 1024;
} // namespace

bool status_failed(long status) { return status < 200 || status >= 300; }

http_request json_request(provider_target target, const std::string &api_key,
                          const nlohmann::json &body, bool sse) {
    http_request request;
    request.url = std::string(target.base_url);
    request.url.append(target.path);
    request.body = body.dump();

    request.headers = {
        {"Authorization", "Bearer " + api_key},
        {"Content-Type", "application/json"},
    };

    if (sse) {
        request.headers.emplace_back("X-DashScope-SSE", "enable");
    }

    return request;
}

json_exchange
request_exchange::exchange_json(const http_client &http,
                                const http_request &request,
                                const std::function<bool()> &cancelled) {
    json_exchange exchange;
    std::string response;
    bool overflowed = false;

    const http_result result = http.post(
        request, cancelled, [&response, &overflowed](std::string_view bytes) {
            if (response.size() + bytes.size() > body_limit_bytes) {
                overflowed = true;

                throw std::runtime_error("provider response exceeded the body "
                                         "limit");
            }

            response.append(bytes);
        });

    if (overflowed) {
        throw std::runtime_error("provider response exceeded the body limit");
    }

    if (result.cancelled || !result.completed) {
        return exchange;
    }

    if (cancelled && cancelled()) {
        return exchange;
    }

    exchange.body = nlohmann::json::parse(response, nullptr, false);

    if (exchange.body.is_discarded() || status_failed(result.status)) {
        return {};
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
