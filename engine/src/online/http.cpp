#include "manotete/engine/online/http.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <curl/curl.h>

#include "manotete/engine/online/curl_runtime.h"

namespace manotete::engine::online {
namespace {
/// The state one libcurl transfer shares with its callbacks: who to ask before
/// consuming a chunk, where to deliver bytes and headers, and the handle whose
/// response code the header callback reads. libcurl hands the callbacks a bare
/// void pointer, so this is the one shape both sides agree on.
struct transfer_context {
    const std::function<bool()> *cancelled = nullptr;
    const std::function<void(std::string_view)> *on_bytes = nullptr;
    const std::function<void(const http_response &)> *on_response = nullptr;
    CURL *curl = nullptr;
    bool handler_failed = false;
};

// A streamed speech response trickles a few bytes per event, so the watchdog
// measures real throughput rather than any single byte: a speech stream that
// stays under 100 bytes per second for the request's stall window is dead,
// while a live one delivers tens of kilobytes per second once it starts.
constexpr long low_speed_limit_bytes_per_second = 100;

// Every provider URL is a constant https, so restricting libcurl to that one
// scheme denies a redirect or a mangled URL any plaintext or file fallback. A
// pointer constant rather than a literal keeps the option wrapper's template
// from instantiating on an array type.
constexpr const char *https_only_protocols = "https";

/// `CURLOPT_XFERINFOFUNCTION` target: libcurl pins this signature, so the four
/// byte counters stay as adjacent parameters instead of a bundled POD.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
int check_progress(void *userdata, [[maybe_unused]] curl_off_t dltotal,
                   [[maybe_unused]] curl_off_t dlnow,
                   [[maybe_unused]] curl_off_t ultotal,
                   [[maybe_unused]] curl_off_t ulnow) {
    auto *context = static_cast<transfer_context *>(userdata);

    try {
        return context->cancelled != nullptr && *context->cancelled &&
                       (*context->cancelled)()
                   ? 1
                   : 0;
    } catch (...) {
        context->handler_failed = true;
        return 1;
    }
}
} // namespace

struct http_client::impl {
    /// The single libcurl seam: the options and info APIs are variadic by
    /// design, so every call funnels through these typed wrappers.
    struct libcurl_api {
        template <typename value_type>
        static void set_option(CURL *curl, CURLoption option,
                               const value_type &value) {
            // The option API is variadic by libcurl's own design.
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
            curl_easy_setopt(curl, option, value);
        }

        template <typename value_type>
        static void query_info(CURL *curl, CURLINFO info, value_type *value) {
            // The info API is variadic by libcurl's own design.
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg)
            curl_easy_getinfo(curl, info, value);
        }
    };

    /// Frees the easy handle the transfer adopted, so a failed transfer never
    /// leaks it.
    struct easy_handle_deleter {
        void operator()(CURL *handle) const { curl_easy_cleanup(handle); }
    };

    /// Frees the header list the request built.
    struct header_list_deleter {
        void operator()(curl_slist *list) const { curl_slist_free_all(list); }
    };

    /// `CURLOPT_HEADERFUNCTION` target: reports the response line and its
    /// content type as soon as the header block ends.
    static std::size_t read_header(char *bytes, std::size_t size,
                                   std::size_t count, void *userdata) {
        auto *context = static_cast<transfer_context *>(userdata);
        const std::size_t total = size * count;

        try {
            if (std::string_view(bytes, total) == "\r\n" &&
                context->on_response != nullptr && *context->on_response) {
                http_response response;

                libcurl_api::query_info(context->curl, CURLINFO_RESPONSE_CODE,
                                        &response.status);

                char *content_type = nullptr;

                libcurl_api::query_info(context->curl, CURLINFO_CONTENT_TYPE,
                                        &content_type);

                if (content_type != nullptr) {
                    response.content_type = content_type;
                }

                (*context->on_response)(response);
            }
        } catch (...) {
            context->handler_failed = true;
            return 0;
        }

        return total;
    }

    /// `CURLOPT_WRITEFUNCTION` target: hands one body chunk to the caller.
    static std::size_t write_body(char *bytes, std::size_t size,
                                  std::size_t count, void *userdata) {
        auto *context = static_cast<transfer_context *>(userdata);
        const std::size_t total = size * count;

        try {
            if (context->cancelled != nullptr && *context->cancelled &&
                (*context->cancelled)()) {
                return 0;
            }

            if (context->on_bytes != nullptr && *context->on_bytes) {
                (*context->on_bytes)(std::string_view(bytes, total));
            }
        } catch (...) {
            context->handler_failed = true;
            return 0;
        }

        return total;
    }

    /// The client carries the outcome of the process-wide init, so a client
    /// built while curl failed to start never runs an uninitialized transfer.
    bool curl_ready = curl_runtime::instance().initialized();
};

http_client::http_client() : impl_(std::make_unique<impl>()) {}

http_client::~http_client() = default;

http_result
http_client::post(const http_request &req,
                  const std::function<bool()> &cancelled,
                  const std::function<void(std::string_view)> &on_bytes) const {
    return send(req, cancelled, on_bytes);
}

http_result http_client::send(
    const http_request &req, const std::function<bool()> &cancelled,
    const std::function<void(std::string_view)> &on_bytes,
    const std::function<void(const http_response &)> &on_response) const {
    http_result result;

    if (!impl_->curl_ready) {
        result.error = "curl global initialization failed";
        return result;
    }

    const std::unique_ptr<CURL, impl::easy_handle_deleter> curl(
        curl_easy_init());

    if (!curl) {
        result.error = "failed to create a curl handle";
        return result;
    }

    transfer_context context;
    context.cancelled = &cancelled;
    context.on_bytes = &on_bytes;
    context.on_response = &on_response;
    context.curl = curl.get();

    impl::libcurl_api::set_option(curl.get(), CURLOPT_URL, req.url.c_str());

    // Every provider URL is a constant https, so restricting libcurl to that
    // one scheme denies a redirect or a mangled URL any plaintext or file
    // fallback.
    impl::libcurl_api::set_option(curl.get(), CURLOPT_PROTOCOLS_STR,
                                  https_only_protocols);

    impl::libcurl_api::set_option(curl.get(), CURLOPT_REDIR_PROTOCOLS_STR,
                                  https_only_protocols);

    impl::libcurl_api::set_option(curl.get(), CURLOPT_POST, 1L);

    impl::libcurl_api::set_option(curl.get(), CURLOPT_POSTFIELDS,
                                  req.body.data());

    impl::libcurl_api::set_option(curl.get(), CURLOPT_POSTFIELDSIZE_LARGE,
                                  static_cast<curl_off_t>(req.body.size()));

    impl::libcurl_api::set_option(curl.get(), CURLOPT_CONNECTTIMEOUT_MS,
                                  static_cast<long>(req.connect_timeout_ms));

    impl::libcurl_api::set_option(curl.get(), CURLOPT_LOW_SPEED_LIMIT,
                                  low_speed_limit_bytes_per_second);

    impl::libcurl_api::set_option(curl.get(), CURLOPT_LOW_SPEED_TIME,
                                  static_cast<long>(req.stall_timeout_seconds));

    if (req.timeout_ms > 0) {
        impl::libcurl_api::set_option(curl.get(), CURLOPT_TIMEOUT_MS,
                                      static_cast<long>(req.timeout_ms));
    }

    impl::libcurl_api::set_option(curl.get(), CURLOPT_WRITEFUNCTION,
                                  impl::write_body);

    impl::libcurl_api::set_option(curl.get(), CURLOPT_WRITEDATA, &context);

    impl::libcurl_api::set_option(curl.get(), CURLOPT_HEADERFUNCTION,
                                  impl::read_header);

    impl::libcurl_api::set_option(curl.get(), CURLOPT_HEADERDATA, &context);

    impl::libcurl_api::set_option(curl.get(), CURLOPT_XFERINFOFUNCTION,
                                  check_progress);

    impl::libcurl_api::set_option(curl.get(), CURLOPT_XFERINFODATA, &context);
    impl::libcurl_api::set_option(curl.get(), CURLOPT_NOPROGRESS, 0L);
    impl::libcurl_api::set_option(curl.get(), CURLOPT_NOSIGNAL, 1L);

#ifdef __ANDROID__
    // A cross-built curl detects no CA store: "auto" skips detection when
    // cross-compiling, and the Android native store is not wired into the
    // mbedtls backend, so every HTTPS transfer fails its certificate check
    // unless the system trust directory is named explicitly. The Android
    // system store is a per-file PEM directory, which the mbedtls backend
    // reads through its path parser.
    impl::libcurl_api::set_option(curl.get(), CURLOPT_CAPATH,
                                  "/system/etc/security/cacerts");
#endif

    std::unique_ptr<curl_slist, impl::header_list_deleter> headers;

    for (const auto &header : req.headers) {
        // A line break in a header value would splice in extra headers, so it
        // fails the request instead of being silently stripped: stripping
        // would change what the caller asked for without telling them. The
        // error names no part of the header so an API key cannot leak.
        if (header.first.find_first_of("\r\n") != std::string::npos ||
            header.second.find_first_of("\r\n") != std::string::npos) {
            result.error = "request header contains a line break";
            return result;
        }

        const std::string line = header.first + ": " + header.second;
        curl_slist *appended = curl_slist_append(headers.get(), line.c_str());

        if (appended == nullptr) {
            result.error = "failed to build the request headers";
            return result;
        }

        // `curl_slist_append` hands back the head of the list it extended, so a
        // non-empty list keeps its head and only the first node is new:
        // adopting with a reset in the other case would free the list being
        // adopted.
        if (appended != headers.get()) {
            headers.reset(appended);
        }
    }

    if (headers) {
        impl::libcurl_api::set_option(curl.get(), CURLOPT_HTTPHEADER,
                                      headers.get());
    }

    const CURLcode code = curl_easy_perform(curl.get());

    if (code == CURLE_OK) {
        result.completed = true;

        long status = 0;

        impl::libcurl_api::query_info(curl.get(), CURLINFO_RESPONSE_CODE,
                                      &status);

        result.status = status;
    } else if (context.handler_failed) {
        result.error = "response handler failed";
    } else if (code == CURLE_ABORTED_BY_CALLBACK ||
               (code == CURLE_WRITE_ERROR && cancelled && cancelled())) {
        result.cancelled = true;
    } else {
        result.error = curl_easy_strerror(code);
    }

    return result;
}
} // namespace manotete::engine::online
