#include "mano/engine/online/http.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <curl/curl.h>

namespace mano::engine::online {

namespace {

constexpr long low_speed_limit_bytes_per_second = 1;
constexpr long low_speed_time_seconds = 60;

std::once_flag global_init_flag;

void ensure_global_init() {
    std::call_once(global_init_flag,
                   [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
}

struct transfer_context {
    const std::function<bool()> *cancelled;
    const std::function<void(std::string_view)> *on_bytes;
    const std::function<void(const http_response &)> *on_response = nullptr;
    CURL *curl = nullptr;
    bool handler_failed = false;
};

std::size_t read_header(char *bytes, std::size_t size, std::size_t count,
                        void *userdata) {
    auto *context = static_cast<transfer_context *>(userdata);
    const std::size_t total = size * count;

    try {
        if (std::string_view(bytes, total) == "\r\n" &&
            context->on_response != nullptr && *context->on_response) {
            http_response response;
            char *content_type = nullptr;

            curl_easy_getinfo(context->curl, CURLINFO_RESPONSE_CODE,
                              &response.status);

            curl_easy_getinfo(context->curl, CURLINFO_CONTENT_TYPE,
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

int check_progress(void *userdata, curl_off_t, curl_off_t, curl_off_t,
                   curl_off_t) {
    auto *context = static_cast<transfer_context *>(userdata);

    try {
        return context->cancelled && *context->cancelled &&
                       (*context->cancelled)()
                   ? 1
                   : 0;
    } catch (...) {
        context->handler_failed = true;
        return 1;
    }
}

std::size_t write_body(char *bytes, std::size_t size, std::size_t count,
                       void *userdata) {
    auto *context = static_cast<transfer_context *>(userdata);
    const std::size_t total = size * count;

    try {
        if (context->cancelled && *context->cancelled &&
            (*context->cancelled)()) {
            return 0;
        }

        if (context->on_bytes && *context->on_bytes) {
            (*context->on_bytes)(std::string_view(bytes, total));
        }
    } catch (...) {
        context->handler_failed = true;
        return 0;
    }

    return total;
}

struct easy_handle_deleter {
    void operator()(CURL *handle) const { curl_easy_cleanup(handle); }
};

struct header_list_deleter {
    void operator()(curl_slist *list) const { curl_slist_free_all(list); }
};

struct mime_deleter {
    void operator()(curl_mime *mime) const { curl_mime_free(mime); }
};

} // namespace

struct http_client::impl {};

http_client::http_client() : impl_(std::make_unique<impl>()) {
    ensure_global_init();
}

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

    const std::unique_ptr<CURL, easy_handle_deleter> curl(curl_easy_init());

    if (!curl) {
        result.error = "failed to create a curl handle";
        return result;
    }

    transfer_context context;
    context.cancelled = &cancelled;
    context.on_bytes = &on_bytes;
    context.on_response = &on_response;
    context.curl = curl.get();

    curl_easy_setopt(curl.get(), CURLOPT_URL, req.url.c_str());
    std::unique_ptr<curl_mime, mime_deleter> mime;

    if (!req.form.empty()) {
        mime.reset(curl_mime_init(curl.get()));

        if (!mime) {
            result.error = "failed to create multipart data";
            return result;
        }

        for (const http_form_part &field : req.form) {
            curl_mimepart *part = curl_mime_addpart(mime.get());

            if (part == nullptr ||
                curl_mime_name(part, field.name.c_str()) != CURLE_OK ||
                curl_mime_data(part, field.value.data(), field.value.size()) !=
                    CURLE_OK ||
                (!field.filename.empty() &&
                 curl_mime_filename(part, field.filename.c_str()) !=
                     CURLE_OK) ||
                (!field.content_type.empty() &&
                 curl_mime_type(part, field.content_type.c_str()) !=
                     CURLE_OK)) {
                result.error = "failed to build multipart data";
                return result;
            }
        }

        curl_easy_setopt(curl.get(), CURLOPT_MIMEPOST, mime.get());
    } else if (req.method == "POST") {
        curl_easy_setopt(curl.get(), CURLOPT_POST, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, req.body.data());

        curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE_LARGE,
                         static_cast<curl_off_t>(req.body.size()));
    }

    if (req.method != "POST") {
        curl_easy_setopt(curl.get(), CURLOPT_CUSTOMREQUEST, req.method.c_str());
    }

    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT_MS,
                     static_cast<long>(req.connect_timeout_ms));

    curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_LIMIT,
                     low_speed_limit_bytes_per_second);

    curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_TIME,
                     low_speed_time_seconds);

    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, write_body);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &context);
    curl_easy_setopt(curl.get(), CURLOPT_HEADERFUNCTION, read_header);
    curl_easy_setopt(curl.get(), CURLOPT_HEADERDATA, &context);
    curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, check_progress);
    curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, &context);
    curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);

    std::unique_ptr<curl_slist, header_list_deleter> headers;

    for (const auto &header : req.headers) {
        const std::string line = header.first + ": " + header.second;
        curl_slist *appended = curl_slist_append(headers.get(), line.c_str());

        if (appended == nullptr) {
            result.error = "failed to build the request headers";
            return result;
        }

        headers.release();
        headers.reset(appended);
    }

    if (headers) {
        curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
    }

    const CURLcode code = curl_easy_perform(curl.get());

    if (code == CURLE_OK) {
        result.completed = true;

        long status = 0;
        curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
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

} // namespace mano::engine::online
