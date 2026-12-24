#include "manotete/engine/online/curl_runtime.h"

#include <curl/curl.h>

namespace manotete::engine::online {
const curl_runtime &curl_runtime::instance() {
    static const curl_runtime runtime;
    return runtime;
}

curl_runtime::curl_runtime()
    : initialized_(curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK) {}

bool curl_runtime::initialized() const { return initialized_; }
} // namespace manotete::engine::online
