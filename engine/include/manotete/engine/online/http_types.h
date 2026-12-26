#ifndef MANOTETE_ENGINE_ONLINE_HTTP_TYPES_H
#define MANOTETE_ENGINE_ONLINE_HTTP_TYPES_H

#include <string>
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
} // namespace manotete::engine::online

#endif // MANOTETE_ENGINE_ONLINE_HTTP_TYPES_H
