#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mano::engine::online {

/** One in-memory multipart field or upload. */
struct http_form_part {
    std::string name;
    std::string value;
    std::string filename;
    std::string content_type;
};

/** One blocking HTTPS request. */
struct http_request {
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    long connect_timeout_ms = 10000;
    std::string method = "POST";
    std::vector<http_form_part> form;
};

/** Headers known before any response body is delivered. */
struct http_response {
    long status = 0;
    std::string content_type;
};

/** The outcome of one request. */
struct http_result {
    bool completed = false;
    bool cancelled = false;
    long status = 0;
    std::string error;
};

/** Synchronous HTTPS POST client; response bytes arrive through callbacks. */
class http_client {
  public:
    http_client();

    ~http_client();
    http_client(const http_client &) = delete;
    http_client &operator=(const http_client &) = delete;

    /** Sends the request and streams every response chunk into `on_bytes`.
        Aborts with `cancelled` set once `cancelled()` returns true. */
    http_result
    post(const http_request &req, const std::function<bool()> &cancelled,
         const std::function<void(std::string_view)> &on_bytes) const;

    /** Sends a request with optional multipart data; `on_response` lets binary
        consumers reject error bodies before interpreting them as audio. */
    http_result
    send(const http_request &req, const std::function<bool()> &cancelled,
         const std::function<void(std::string_view)> &on_bytes,
         const std::function<void(const http_response &)> &on_response = {})

        const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::engine::online
