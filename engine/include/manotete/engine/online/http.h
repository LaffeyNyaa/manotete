#ifndef MANOTETE_ENGINE_ONLINE_HTTP_H
#define MANOTETE_ENGINE_ONLINE_HTTP_H

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace manotete::engine::online {
/// One blocking HTTPS POST request.
struct http_request {
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    long connect_timeout_ms = 10000;

    /// Low-speed watchdog window in seconds: the transfer aborts when its
    /// throughput stays under one byte per second for this long. Zero disables
    /// the watchdog, which a non-streaming call needs because it receives no
    /// bytes until the whole message is generated.
    long stall_timeout_seconds = 60;

    /// Overall transfer timeout in milliseconds; zero means no total timeout,
    /// so a caller that expects no bytes for a long time can still bound a
    /// dead provider.
    long timeout_ms = 0;
};

/// Headers known before any response body is delivered.
struct http_response {
    long status = 0;
    std::string content_type;
};

struct http_result {
    bool completed = false;
    bool cancelled = false;
    long status = 0;
    std::string error;
};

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
