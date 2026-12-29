#include "manotete/engine/online/http.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/online/curl_runtime.h"
#include "manotete/engine/online/http_types.h"
#include "manotete/engine/online/text_buffer.h"

// A streamed speech response trickles a few bytes per event, so the watchdog
// measures real throughput rather than any single byte: a speech stream that
// stays under 100 bytes per second for the request's stall window is dead,
// while a live one delivers tens of kilobytes per second once it starts.
static const long LOW_SPEED_LIMIT_BYTES_PER_SECOND = 100L;

// Every provider URL is a constant https, so restricting libcurl to that one
// scheme denies a redirect or a mangled URL any plaintext or file fallback. A
// pointer variable rather than a literal keeps the curl option type check
// from rejecting the array type of a string literal.
static const char *const HTTPS_ONLY_PROTOCOLS = "https";

#ifdef __ANDROID__
// The Android system store is a per-file PEM directory, which the mbedtls
// backend reads through its path parser.
static const char *const ANDROID_CA_PATH = "/system/etc/security/cacerts";
#endif

struct mano_http_client {
    bool curl_ready;
};

typedef struct transfer_context {
    mano_cancelled_fn_t cancelled;
    mano_bytes_fn_t on_bytes;
    mano_response_fn_t on_response;
    void *user;
    CURL *curl;
} transfer_context;

// Replaces `target` with a NUL-terminated copy of `size` bytes at `value`; a
// NULL `value` with a non-zero size is rejected and an allocation failure
// leaves `target` untouched.
static mano_status_t replace_text(char **target, const char *value,
                                  size_t value_size) {
    if (value == NULL && value_size != 0U) {
        return MANO_ERR_INVALID;
    }

    char *copy = mano_text_duplicate(value, value_size);

    if (copy == NULL) {
        return MANO_ERR_ALLOC;
    }

    free(*target);
    *target = copy;
    return MANO_OK;
}

static bool has_line_break(const char *text, size_t size) {
    return size != 0U && (memchr(text, '\r', size) != NULL ||
                          memchr(text, '\n', size) != NULL);
}

mano_http_request_t mano_http_request_default(void) {
    mano_http_request_t request = {0};

    request.connect_timeout_ms = MANO_HTTP_DEFAULT_CONNECT_TIMEOUT_MS;
    request.stall_timeout_seconds = MANO_HTTP_DEFAULT_STALL_TIMEOUT_SECONDS;
    return request;
}

void mano_http_request_destroy(mano_http_request_t *request) {
    if (request == NULL) {
        return;
    }

    free(request->url);
    free(request->body);

    for (size_t index = 0U; index < request->header_count; ++index) {
        free(request->headers[index].name);
        free(request->headers[index].value);
    }

    free(request->headers);
    *request = mano_http_request_default();
}

mano_status_t mano_http_request_set_url(mano_http_request_t *request,
                                        const char *url, size_t size) {
    if (request == NULL) {
        return MANO_ERR_INVALID;
    }

    return replace_text(&request->url, url, size);
}

mano_status_t mano_http_request_set_body(mano_http_request_t *request,
                                         const char *body, size_t size) {
    if (request == NULL) {
        return MANO_ERR_INVALID;
    }

    return replace_text(&request->body, body, size);
}

mano_status_t mano_http_request_add_header(mano_http_request_t *request,
                                           const char *name, size_t name_size,
                                           const char *value,
                                           size_t value_size) {
    if (request == NULL || (name == NULL && name_size != 0U) ||
        (value == NULL && value_size != 0U)) {
        return MANO_ERR_INVALID;
    }

    if (request->header_count >= SIZE_MAX / sizeof(mano_http_header_t)) {
        return MANO_ERR_RANGE;
    }

    char *name_copy = mano_text_duplicate(name, name_size);
    char *value_copy = mano_text_duplicate(value, value_size);

    if (name_copy == NULL || value_copy == NULL) {
        free(name_copy);
        free(value_copy);
        return MANO_ERR_ALLOC;
    }

    const size_t count = request->header_count + 1U;

    mano_http_header_t *grown =
        realloc(request->headers, count * sizeof(mano_http_header_t));

    if (grown == NULL) {
        free(name_copy);
        free(value_copy);
        return MANO_ERR_ALLOC;
    }

    grown[request->header_count].name = name_copy;
    grown[request->header_count].value = value_copy;
    request->headers = grown;
    request->header_count = count;
    return MANO_OK;
}

void mano_http_result_destroy(mano_http_result_t *result) {
    if (result == NULL) {
        return;
    }

    free(result->error);
    *result = (mano_http_result_t){0};
}

mano_http_client_t *mano_http_client_create(void) {
    mano_http_client_t *client = calloc(1U, sizeof(mano_http_client_t));

    if (client == NULL) {
        return NULL;
    }

    client->curl_ready =
        mano_curl_runtime_initialized(mano_curl_runtime_instance());

    return client;
}

void mano_http_client_destroy(mano_http_client_t *client) { free(client); }

// Stores `message` as the owned error text of `result`; an allocation failure
// is reported through `result.status`.
static mano_http_result_t store_error(mano_http_result_t result,
                                      const char *message) {
    char *error = mano_text_duplicate(message, strlen(message));

    if (error == NULL) {
        result.status = MANO_ERR_ALLOC;
        result.error = NULL;
        return result;
    }

    result.error = error;
    return result;
}

static int check_progress(void *userdata, curl_off_t dltotal, curl_off_t dlnow,
                          curl_off_t ultotal, curl_off_t ulnow) {
    transfer_context *context = userdata;

    (void)dltotal;
    (void)dlnow;
    (void)ultotal;
    (void)ulnow;

    return context->cancelled != NULL && context->cancelled(context->user) ? 1
                                                                           : 0;
}

// libcurl calls this once per header line, including the blank line that ends
// the response headers; that blank line is where the status and content type
// are reported before any body byte arrives.
static size_t read_header(char *bytes, size_t size, size_t count,
                          void *userdata) {
    transfer_context *context = userdata;
    const size_t total = size * count;

    if (context->on_response != NULL && total == 2U && bytes[0] == '\r' &&
        bytes[1] == '\n') {
        mano_http_response_t response = {0};

        curl_easy_getinfo(context->curl, CURLINFO_RESPONSE_CODE,
                          &response.status);

        char *content_type = NULL;
        curl_easy_getinfo(context->curl, CURLINFO_CONTENT_TYPE, &content_type);

        if (content_type != NULL) {
            response.content_type = content_type;
            response.content_type_size = strlen(content_type);
        }

        context->on_response(&response, context->user);
    }

    return total;
}

static size_t write_body(char *bytes, size_t size, size_t count,
                         void *userdata) {
    transfer_context *context = userdata;
    const size_t total = size * count;

    if (context->cancelled != NULL && context->cancelled(context->user)) {
        return 0U;
    }

    if (context->on_bytes != NULL) {
        context->on_bytes(bytes, total, context->user);
    }

    return total;
}

static void apply_base_options(transfer_context *context,
                               const mano_http_request_t *request) {
    CURL *curl = context->curl;

    // The request texts are owned copies; a request with no URL or body still
    // needs a non-NULL pointer for the option call, so an empty literal stands
    // in for the missing one.
    curl_easy_setopt(curl, CURLOPT_URL,
                     request->url == NULL ? "" : request->url);

    // Every provider URL is a constant https, so restricting libcurl to that
    // one scheme denies a redirect or a mangled URL any plaintext or file
    // fallback.
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, HTTPS_ONLY_PROTOCOLS);
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, HTTPS_ONLY_PROTOCOLS);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);

    curl_easy_setopt(curl, CURLOPT_POSTFIELDS,
                     request->body == NULL ? "" : request->body);

    curl_easy_setopt(
        curl, CURLOPT_POSTFIELDSIZE_LARGE,
        (curl_off_t)(request->body == NULL ? 0U : strlen(request->body)));

    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS,
                     request->connect_timeout_ms);

    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT,
                     LOW_SPEED_LIMIT_BYTES_PER_SECOND);

    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME,
                     request->stall_timeout_seconds);

    if (request->timeout_ms > 0L) {
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, request->timeout_ms);
    }

    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, context);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, read_header);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, context);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, check_progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, context);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

#ifdef __ANDROID__
    curl_easy_setopt(curl, CURLOPT_CAPATH, ANDROID_CA_PATH);
#endif
}

// Builds the curl header list; on failure the list is released and `error`
// names a fixed diagnostic.
static struct curl_slist *build_headers(const mano_http_request_t *request,
                                        const char **error) {
    struct curl_slist *headers = NULL;

    for (size_t index = 0U; index < request->header_count; ++index) {
        const mano_http_header_t *header = &request->headers[index];
        const char *name = header->name == NULL ? "" : header->name;
        const char *value = header->value == NULL ? "" : header->value;

        // A line break in a header value would splice in extra headers, so it
        // fails the request instead of being silently stripped. The error names
        // no part of the header so an API key cannot leak.
        if (has_line_break(name, strlen(name)) ||
            has_line_break(value, strlen(value))) {
            curl_slist_free_all(headers);
            *error = "request header contains a line break";
            return NULL;
        }

        mano_online_text_buffer_t line = {0};

        mano_status_t status =
            mano_online_text_buffer_add(&line, name, strlen(name));

        if (status == MANO_OK) {
            status = mano_online_text_buffer_add(&line, ": ", 2U);
        }

        if (status == MANO_OK) {
            status = mano_online_text_buffer_add(&line, value, strlen(value));
        }

        if (status != MANO_OK) {
            mano_online_text_buffer_destroy(&line);
            curl_slist_free_all(headers);
            *error = "failed to build the request headers";
            return NULL;
        }

        struct curl_slist *appended = curl_slist_append(headers, line.data);

        mano_online_text_buffer_destroy(&line);

        if (appended == NULL) {
            curl_slist_free_all(headers);
            *error = "failed to build the request headers";
            return NULL;
        }

        headers = appended;
    }

    return headers;
}

mano_http_result_t mano_http_client_send(const mano_http_client_t *client,
                                         const mano_http_request_t *request,
                                         mano_cancelled_fn_t cancelled,
                                         mano_bytes_fn_t on_bytes,
                                         mano_response_fn_t on_response,
                                         void *user) {
    mano_http_result_t result = {0};

    if (client == NULL || request == NULL) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    if (!client->curl_ready) {
        result.status = MANO_OK;
        result = store_error(result, "curl global initialization failed");
        return result;
    }

    CURL *curl = curl_easy_init();

    if (curl == NULL) {
        result.status = MANO_OK;
        result = store_error(result, "failed to create a curl handle");
        return result;
    }

    transfer_context context = {cancelled, on_bytes, on_response, user, curl};

    apply_base_options(&context, request);

    const char *header_error = NULL;
    struct curl_slist *headers = build_headers(request, &header_error);

    if (header_error != NULL) {
        curl_easy_cleanup(curl);
        result.status = MANO_OK;
        result = store_error(result, header_error);
        return result;
    }

    if (headers != NULL) {
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    }

    const CURLcode code = curl_easy_perform(curl);

    if (code == CURLE_OK) {
        result.completed = true;

        long status = 0L;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        result.http_status = status;
    } else if (code == CURLE_ABORTED_BY_CALLBACK ||
               (code == CURLE_WRITE_ERROR && cancelled != NULL &&
                cancelled(user))) {
        result.cancelled = true;
    } else {
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        result = store_error(result, curl_easy_strerror(code));
        return result;
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    result.status = MANO_OK;
    return result;
}

mano_http_result_t mano_http_client_post(const mano_http_client_t *client,
                                         const mano_http_request_t *request,
                                         mano_cancelled_fn_t cancelled,
                                         mano_bytes_fn_t on_bytes, void *user) {
    return mano_http_client_send(client, request, cancelled, on_bytes, NULL,
                                 user);
}
