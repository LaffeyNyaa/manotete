#ifndef MANOTETE_ENGINE_ONLINE_REQUEST_TYPES_H
#define MANOTETE_ENGINE_ONLINE_REQUEST_TYPES_H

#include <string_view>

#include <nlohmann/json.hpp>

namespace manotete::engine::online::request_detail {
/// Where a provider call goes: a path joined onto the provider's own base. The
/// two halves are plain text that used to sit next to each other in every
/// request builder, where one swap posts a bearer key to another site, so they
/// travel as one named value instead.
struct provider_target {
    std::string_view base_url;
    std::string_view path;
};

/// One JSON POST and its parsed body. `completed` is false for a cancelled
/// call, a broken transfer, a body that is not JSON and a non-2xx status, so a
/// provider's own failure payload is checked only once `completed` holds:
/// DashScope signals it with a top-level `code`, TokenHub with `error`.
struct json_exchange {
    bool completed = false;
    nlohmann::json body;
};
} // namespace manotete::engine::online::request_detail

#endif // MANOTETE_ENGINE_ONLINE_REQUEST_TYPES_H
