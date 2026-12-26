#ifndef MANOTETE_ENGINE_ONLINE_HTTP_H
#define MANOTETE_ENGINE_ONLINE_HTTP_H

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/online/http_types.h"

namespace manotete::engine::online {
/// Synchronous HTTPS POST client; response bytes arrive through callbacks.
class http_client {
  public:
    http_client();

    ~http_client();
    http_client(const http_client &) = delete;
    http_client &operator=(const http_client &) = delete;
    http_client(http_client &&) = delete;
    http_client &operator=(http_client &&) = delete;

    /// Sends the request and streams every response chunk into `on_bytes`.
    /// Aborts with `cancelled` set once `cancelled()` returns true.
    /// @throws std::bad_alloc when a container or string grows.
    http_result
    post(const http_request &req, const std::function<bool()> &cancelled,
         const std::function<void(std::string_view)> &on_bytes) const;

    /// Posts a request; `on_response` lets binary consumers reject error bodies
    /// before interpreting them as audio.
    /// @throws std::bad_alloc when a container or string grows.
    http_result
    send(const http_request &req, const std::function<bool()> &cancelled,
         const std::function<void(std::string_view)> &on_bytes,
         const std::function<void(const http_response &)> &on_response = {})
        const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_HTTP_H
